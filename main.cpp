#include <QtWidgets>
#include <QtMultimedia>
#include <QVideoWidget>
#include <functional>

struct Clip { QString path; qint64 in=0, out=0, dur=0; bool audio=false, image=false; double vol=1, fade=0; bool denoise=false;
    double speed=1, zoom=1, x=0, y=0, crop=0; int rot=0, filter=0, bright=0, contrast=0, sat=0; bool flip=false, reverse=false; QString lut, bg="#000000";
    int c1=0, c2=0, c3=0, hc=0, hue=0, hsat=0, hlight=0, effect=0, trans=0;
    qint64 len() const { return qint64((out-in)/speed); } };
struct Item { bool text=false; QString data, font="Arial", color="#ffffff"; qint64 start=0, in=0, len=3000, dur=0; double vol=1, fade=0; int size=64, pos=2; bool box=false; int anim=0; bool denoise=false; bool layer=false, image=false, move=false, chroma=false, circle=false; double ox=0, oy=0, ex=0, ey=0, scale=0.4, opacity=1; int blend=0; };
struct Doc { QList<Clip> clips; QList<Item> items; QList<qint64> marks; };
static QString tool(const QString &n){ return QCoreApplication::applicationDirPath()+"/"+n+".exe"; }
static QString stamp(qint64 ms){ return QTime(0,0).addMSecs(int(ms)).toString("mm:ss.zzz"); }
static QString sec(qint64 ms){ return QString::number(ms/1000.0,'f',3); }
static double gain(double vol,double fade,qint64 at,qint64 len){ double f=fade*1000; return f>0?vol*qBound(0.0,qMin(at,len-at)/f,1.0):vol; }

static void paintText(QPainter &p,QSize s,const Item &t){
    QFont f(t.font); f.setPixelSize(qMax(8,t.size*qMin(s.width(),s.height())/1080)); f.setBold(true); QFontMetrics m(f);
    QStringList lines=t.data.split('\n'); int h=m.height()*lines.size();
    int y=t.pos==0?s.height()/12:t.pos==1?(s.height()-h)/2:s.height()-h-s.height()/12;
    p.setRenderHint(QPainter::Antialiasing);
    for(const QString &l:lines){ int w=m.horizontalAdvance(l), x=(s.width()-w)/2;
        if(t.box) p.fillRect(x-12,y,w+24,m.height(),QColor(0,0,0,170));
        QPainterPath path; path.addText(x,y+m.ascent(),f,l);
        if(!t.box) p.strokePath(path,QPen(Qt::black,qMax(2,f.pixelSize()/10)));
        p.fillPath(path,QColor(t.color)); y+=m.height(); }
}

struct Grade { double b,c,s,w; };
static Grade grade(const Clip &k){ static const Grade f[]={{0,1,1,0},{0,1.1,0,0},{0.02,1,1.05,0.12},{0,1.05,1,-0.12},{0,1.15,1.4,0},{0.04,0.9,0.7,0.06}};
    Grade g=f[qBound(0,k.filter,5)]; return {g.b+k.bright/200.0, g.c*(1+k.contrast/100.0), g.s*(1+k.sat/100.0), g.w}; }
static QImage applyLook(const QImage &src,const Clip &k){
    QImage m=src.width()>640||src.height()>640?src.scaled(640,640,Qt::KeepAspectRatio):src;
    if(k.crop>0) m=m.copy(int(m.width()*k.crop),int(m.height()*k.crop),int(m.width()*(1-2*k.crop)),int(m.height()*(1-2*k.crop)));
    if(k.flip) m=m.mirrored(true,false);
    if(k.rot) m=m.transformed(QTransform().rotate(k.rot*90));
    Grade g=grade(k); if(g.b==0&&g.c==1&&g.s==1&&g.w==0) return m;
    m=m.convertToFormat(QImage::Format_RGB32);
    for(int y=0;y<m.height();y++){ QRgb *p=reinterpret_cast<QRgb*>(m.scanLine(y));
        for(int x=0;x<m.width();x++){ double c[3]={double(qRed(p[x])),double(qGreen(p[x])),double(qBlue(p[x]))}; double l=0.299*c[0]+0.587*c[1]+0.114*c[2]; int o[3];
            for(int i=0;i<3;i++){ double v=l+(c[i]-l)*g.s; v=(v-128)*g.c+128+g.b*255+(i==0?g.w*60:i==2?-g.w*60:0); o[i]=qBound(0,int(v),255); }
            p[x]=qRgb(o[0],o[1],o[2]); } }
    return m;
}

static void paintLayer(QPainter &p,QSize s,const Item &t,qint64 at){
    static QHash<QString,QImage> pics; QImage m;
    if(t.image){ QString key=t.data+(t.chroma?"|k":""); if(!pics.contains(key)){ QImage i=QImage(t.data).scaled(960,960,Qt::KeepAspectRatio).convertToFormat(QImage::Format_ARGB32);
            if(t.chroma) for(int y=0;y<i.height();y++) for(int x=0;x<i.width();x++){ QRgb c=i.pixel(x,y); if(qGreen(c)>90&&qGreen(c)>qRed(c)*1.4&&qGreen(c)>qBlue(c)*1.4) i.setPixel(x,y,0); }
            pics.insert(key,i); } m=pics.value(key); }
    double w=s.width()*t.scale, h=m.isNull()?w*9/16:w*m.height()/m.width(), k=t.move?qBound(0.0,double(at)/t.len,1.0):0, d=qMax(1.0,qMin<double>(500,t.len/2.0));
    QRectF r((s.width()-w)/2+s.width()*(t.ox+(t.ex-t.ox)*k),(s.height()-h)/2+s.height()*(t.oy+(t.ey-t.oy)*k),w,h);
    if(t.anim==2) r.translate(0,s.height()*0.08*qMax(0.0,1-at/d));
    p.save(); p.setOpacity(t.opacity*(t.anim==1?qBound(0.0,qMin(at,t.len-at)/d,1.0):1.0));
    if(t.blend==1) p.setCompositionMode(QPainter::CompositionMode_Screen); if(t.blend==2) p.setCompositionMode(QPainter::CompositionMode_Multiply);
    if(t.circle){ QPainterPath c; c.addEllipse(r); p.setClipPath(c,Qt::IntersectClip); }
    if(t.image) p.drawImage(r,m); else { p.fillRect(r,QColor(60,90,150,160)); p.setPen(Qt::white); p.drawText(r,Qt::AlignCenter,"طبقة فيديو (تظهر في المعاينة الدقيقة)"); }
    p.restore();
}

class Preview : public QWidget {
public:
    Doc *doc=nullptr; QImage frame, exact; Clip look; QSize out{1920,1080}; qint64 head=0;
    Preview(){ setMinimumSize(320,240); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); QSize s=out.scaled(size(),Qt::KeepAspectRatio);
        p.translate((width()-s.width())/2,(height()-s.height())/2); QRect r(QPoint(0,0),s); p.fillRect(r,Qt::black); p.setClipRect(r);
        if(!exact.isNull()) p.drawImage(r,exact);
        else if(!frame.isNull()){ p.fillRect(r,QColor(look.bg)); QImage m=applyLook(frame,look); QSize v=m.size().scaled(s*look.zoom,Qt::KeepAspectRatio);
            p.drawImage(QRect(QPoint(int((s.width()-v.width())/2+look.x*s.width()),int((s.height()-v.height())/2+look.y*s.height())),v),m); }
        qint64 start=0; for(int i=0;i<doc->clips.size();i++){ const Clip &c=doc->clips[i]; qint64 at=head-start, len=c.len(); start+=len; if(at<0||at>=len) continue;
            auto veil=[&](int type,double a){ QColor q(type==1?Qt::black:Qt::white); q.setAlphaF(float(qBound(0.0,a,1.0))); p.fillRect(r,q); };
            if(c.trans&&at<500) veil(c.trans,1-at/500.0);
            if(i+1<doc->clips.size()&&doc->clips[i+1].trans&&len-at<500) veil(doc->clips[i+1].trans,1-(len-at)/500.0); }
        for(auto &t:doc->items) if(t.layer&&head>=t.start&&head<t.start+t.len) paintLayer(p,s,t,head-t.start);
        for(auto &t:doc->items) if(t.text&&head>=t.start&&head<t.start+t.len) { qint64 at=head-t.start; double d=qMax(1.0,qMin<double>(500,t.len/2.0)); p.save();
            if(t.anim==1) p.setOpacity(qBound(0.0,qMin(at,t.len-at)/d,1.0));
            if(t.anim==2) p.translate(0,s.height()*0.08*qMax(0.0,1-at/d));
            paintText(p,s,t); p.restore(); }
    }
};

class Timeline : public QWidget {
public:
    Doc *doc=nullptr; int track=0, sel=-1; double pps=60; qint64 head=0;
    std::function<void(qint64)> seek; std::function<void()> push, changed;
    Timeline(){ setMinimumHeight(180); setLayoutDirection(Qt::LeftToRight); }
    void refresh(){ qint64 t=0; for(auto &c:doc->clips) t+=c.len(); for(auto &i:doc->items) t=qMax(t,i.start+i.len); setMinimumWidth(int(t*pps/1000)+200); update(); }
private:
    int mode=0; double downX=0; Clip oc; Item oi; bool saved=false;
    QRectF clipRect(int i){ qint64 s=0; for(int k=0;k<i;k++) s+=doc->clips[k].len(); return QRectF(s*pps/1000,54,doc->clips[i].len()*pps/1000,54); }
    QRectF itemRect(int i){ const Item &t=doc->items[i]; return QRectF(t.start*pps/1000,t.text?22:t.layer?146:114,t.len*pps/1000,28); }
    void box(QPainter &p,QRectF r,const char *color,bool on,const QString &label){ p.fillRect(r,QColor(color)); p.setPen(QPen(QColor(on?"#ff8a2a":"#4a6296"),on?3:1)); p.drawRect(r); p.setPen(Qt::white); p.drawText(r.adjusted(8,2,-6,-2),Qt::AlignLeft|Qt::AlignVCenter,label); }
protected:
    void paintEvent(QPaintEvent*) override {
        QPainter p(this); p.fillRect(rect(),QColor("#0f1529")); p.setPen(QColor("#8a93ad"));
        for(int s=0;s*pps<width();s+=5) p.drawText(int(s*pps)+2,14,stamp(s*1000).left(5));
        for(int i=0;i<doc->clips.size();i++) box(p,clipRect(i),"#26406e",track==0&&sel==i,QFileInfo(doc->clips[i].path).fileName());
        for(int i=0;i<doc->items.size();i++){ const Item &t=doc->items[i]; box(p,itemRect(i),t.text?"#6b3d1e":t.layer?"#4b2a6b":"#1d5c55",track==1&&sel==i,t.text?t.data:QFileInfo(t.data).fileName()); }
        p.setPen(QPen(QColor("#ffd23f"),1)); for(qint64 m:doc->marks){ int mx=int(m*pps/1000); p.drawLine(mx,16,mx,height()); p.drawText(mx+2,150,"♪"); }
        p.setPen(QPen(QColor("#ff8a2a"),2)); int h=int(head*pps/1000); p.drawLine(h,0,h,height());
    }
    void mousePressEvent(QMouseEvent *e) override {
        QPointF q=e->position(); sel=-1; mode=0; saved=false; downX=q.x(); QRectF r;
        for(int i=0;i<doc->clips.size();i++) if(clipRect(i).contains(q)){ track=0; sel=i; r=clipRect(i); oc=doc->clips[i]; }
        for(int i=0;i<doc->items.size();i++) if(itemRect(i).contains(q)){ track=1; sel=i; r=itemRect(i); oi=doc->items[i]; }
        if(sel>=0) mode=q.x()-r.left()<8?1:r.right()-q.x()<8?2:3;
        seek(qint64(q.x()*1000/pps)); update();
    }
    void mouseMoveEvent(QMouseEvent *e) override {
        qint64 d=qint64((e->position().x()-downX)*1000/pps);
        if(!mode||qAbs(e->position().x()-downX)<4||(mode==3&&track==0)) return;
        if(!saved){ push(); saved=true; }
        if(track==0){ Clip &c=doc->clips[sel];
            if(mode==1&&!c.image) c.in=qBound<qint64>(0,oc.in+qint64(d*oc.speed),oc.out-100);
            else if(mode==1) c.out=qMax<qint64>(100,oc.out-d);
            else c.out=qBound<qint64>(c.in+100,oc.out+qint64(d*oc.speed),c.image?3600000:c.dur); }
        else { Item &t=doc->items[sel];
            if(mode==3) t.start=qMax<qint64>(0,oi.start+d);
            else if(mode==1){ qint64 k=qBound<qint64>(-qMin(oi.start,t.text?oi.start:oi.in),d,oi.len-100); t.start=oi.start+k; t.len=oi.len-k; if(!t.text) t.in=oi.in+k; }
            else t.len=qBound<qint64>(100,oi.len+d,t.text?3600000:t.dur-t.in); }
        refresh();
    }
    void mouseReleaseEvent(QMouseEvent *e) override {
        if(mode==3&&track==0) for(int i=0;i<doc->clips.size();i++) if(i!=sel&&clipRect(i).contains(e->position())){ push(); doc->clips.move(sel,i); sel=i; saved=true; break; }
        mode=0; if(saved) changed();
    }
    void wheelEvent(QWheelEvent *e) override { if(e->modifiers()&Qt::ControlModifier){ pps=qBound(5.0,pps*(e->angleDelta().y()>0?1.25:0.8),400.0); refresh(); } else e->ignore(); }
};

static QStringList lookFilters(const Clip &c,QSize s,const QString &lut,const QString &dir){
    QStringList fx; Grade gr=grade(c);
            if(c.crop>0) fx<<QString("crop=iw*%1:ih*%1").arg(1-2*c.crop);
            if(!lut.isEmpty()&&QFile::exists(dir+"/"+lut)) fx<<"lut3d="+lut;
            if(gr.b!=0||gr.c!=1||gr.s!=1) fx<<QString("eq=brightness=%1:contrast=%2:saturation=%3").arg(gr.b).arg(gr.c).arg(gr.s);
            if(gr.w!=0) fx<<QString("colorbalance=rm=%1:bm=%2").arg(gr.w).arg(-gr.w);
            if(c.c1||c.c2||c.c3) fx<<QString("curves=master='0/0 0.25/%1 0.5/%2 0.75/%3 1/1'").arg(0.25+c.c1/100.0).arg(0.5+c.c2/100.0).arg(0.75+c.c3/100.0);
            if(c.hue||c.hsat||c.hlight){ static const char *cl[]={"r","y","g","c","b","m"}; fx<<QString("huesaturation=hue=%1:saturation=%2:intensity=%3:colors=%4").arg(c.hue).arg(c.hsat/100.0).arg(c.hlight/100.0).arg(cl[qBound(0,c.hc,5)]); }
            if(c.flip) fx<<"hflip";
            if(c.rot==1) fx<<"transpose=1"; if(c.rot==2) fx<<"hflip,vflip"; if(c.rot==3) fx<<"transpose=2";
            fx<<QString("scale=%1:%2:force_original_aspect_ratio=decrease:force_divisible_by=2").arg(int(s.width()*c.zoom)).arg(int(s.height()*c.zoom));
            if(c.effect==1) fx<<"gblur=sigma=6"; if(c.effect==2) fx<<"vignette"; if(c.effect==3) fx<<"noise=alls=25:allf=t"; if(c.effect==4) fx<<"negate"; if(c.effect==5) fx<<"unsharp=5:5:1.5";
            return fx;
}

class Window : public QMainWindow {
    Doc doc; QList<Doc> undoS, redoS;
    QMediaPlayer player; QAudioOutput audio; QVideoSink sink;
    QList<QMediaPlayer*> sounds;
    Preview *view=new Preview; Timeline *line=new Timeline; QListWidget *media=new QListWidget; QLabel *time=new QLabel;
    QComboBox *aspect=new QComboBox, *quality=new QComboBox, *fps=new QComboBox;
    QMediaCaptureSession capture; QAudioInput mic; QMediaRecorder rec; qint64 recStart=0;
    QProcess still; QTimer stillTimer; QTemporaryDir stillDir;
    QProcess builder; QTemporaryDir cache; QSet<QString> failed; QString building; qint64 base=0;
    int current=-1; qint64 head=0, pending=0; bool playing=false; QElapsedTimer clock;

    qint64 lenOf(int i){ return doc.clips[i].len(); }
    qint64 startOf(int i){ qint64 s=0; for(int k=0;k<i;k++) s+=lenOf(k); return s; }
    qint64 total(){ return startOf(doc.clips.size()); }
    QString autosave(){ QString d=QStandardPaths::writableLocation(QStandardPaths::AppDataLocation); QDir().mkpath(d); return d+"/autosave.mnt"; }
    void push(){ undoS.append(doc); redoS.clear(); }
    void changed(){
        playing=false; player.stop(); current=-1; view->frame=QImage();
        qDeleteAll(sounds); sounds.clear();
        for(auto &t:doc.items){ QMediaPlayer *m=nullptr; if(!t.text&&!t.layer){ m=new QMediaPlayer(this); m->setAudioOutput(new QAudioOutput(m)); QString clean=cache.filePath(cleanName(t)); m->setSource(QUrl::fromLocalFile(t.denoise&&QFile::exists(clean)?clean:t.data)); } sounds.append(m); }
        if(line->sel>=(line->track?doc.items.size():doc.clips.size())) line->sel=-1;
        line->refresh(); seek(qMin(head,total())); buildNext();
    }
    static QString hash(const QString &t){ return QCryptographicHash::hash(t.toUtf8(),QCryptographicHash::Md5).toHex(); }
    static bool needsProxy(const Clip &c){ Grade g=grade(c); return !c.image&&(g.b!=0||g.c!=1||g.s!=1||g.w!=0||!c.lut.isEmpty()||c.c1||c.c2||c.c3||c.hue||c.hsat||c.hlight||c.reverse||c.denoise||c.effect); }
    QString proxyName(const Clip &c){ return hash(QStringList{c.path,QString::number(c.in),QString::number(c.out),c.lut,QString::number(c.filter),QString::number(c.bright),QString::number(c.contrast),QString::number(c.sat),
        QString::number(c.c1),QString::number(c.c2),QString::number(c.c3),QString::number(c.hc),QString::number(c.hue),QString::number(c.hsat),QString::number(c.hlight),QString::number(c.reverse),QString::number(c.denoise),QString::number(c.effect)}.join("|"))+".mp4"; }
    QString cleanName(const Item &t){ return hash(t.data)+".wav"; }
    void buildNext(){
        if(builder.state()!=QProcess::NotRunning) return;
        for(const Clip &c:doc.clips){ if(!needsProxy(c)) continue; QString name=proxyName(c); if(failed.contains(name)||QFile::exists(cache.filePath(name))) continue;
            Clip k=c; k.crop=0; k.flip=false; k.rot=0; k.zoom=1; QString lut;
            if(!c.lut.isEmpty()){ QFile::copy(c.lut,cache.filePath(name+".cube")); lut=name+".cube"; }
            QStringList vf=lookFilters(k,view->out/2,lut,cache.path()), af; vf<<"format=yuv420p";
            if(c.denoise) af<<"afftdn"; if(c.reverse){ vf<<"reverse"; af<<"areverse"; } if(af.isEmpty()) af<<"anull";
            start(name,{"-y","-v","error","-ss",sec(c.in),"-t",sec(c.out-c.in),"-i",c.path,"-vf",vf.join(","),"-af",af.join(","),"-c:v","libx264","-preset","ultrafast","-c:a","aac"}); return; }
        for(const Item &t:doc.items){ if(t.text||!t.denoise) continue; QString name=cleanName(t); if(failed.contains(name)||QFile::exists(cache.filePath(name))) continue;
            start(name,{"-y","-v","error","-i",t.data,"-vn","-af","afftdn"}); return; }
        statusBar()->clearMessage();
    }
    void start(const QString &name,QStringList args){
        building=name; args<<cache.filePath("part_"+name); statusBar()->showMessage("جاري تجهيز المعاينة المباشرة...");
        builder.setWorkingDirectory(cache.path()); builder.start(tool("ffmpeg"),args);
    }
    void exactFrame(){
        if(playing||current<0||current>=doc.clips.size()) return;
        if(still.state()!=QProcess::NotRunning){ stillTimer.start(); return; }
        const Clip &c=doc.clips[current]; QSize s=view->out/2; qint64 off=qint64(qBound<qint64>(0,head-startOf(current),qMax<qint64>(0,lenOf(current)-40))*c.speed);
        QString lut, out=stillDir.filePath("still.png"); QFile::remove(out); QFile::remove(stillDir.filePath("still.cube"));
        if(!c.lut.isEmpty()&&QFile::copy(c.lut,stillDir.filePath("still.cube"))) lut="still.cube";
        QStringList args{"-y","-v","error"}; if(!c.image) args<<"-ss"<<sec(c.reverse?qMax(c.in,c.out-off-40):c.in+off);
        QString g=QString("[0:v]%1[fg];color=c=0x%2:s=%3x%4[bg];[bg][fg]overlay=x=(W-w)/2+(%5):y=(H-h)/2+(%6)")
            .arg(lookFilters(c,s,lut,stillDir.path()).join(","),c.bg.mid(1)).arg(s.width()).arg(s.height()).arg(int(c.x*s.width())).arg(int(c.y*s.height()));
        args<<"-i"<<c.path<<"-filter_complex"<<g<<"-frames:v"<<"1"<<out;
        still.setProperty("at",head); still.setWorkingDirectory(stillDir.path()); still.start(tool("ffmpeg"),args);
    }
    void sync(bool force){
        view->exact=QImage(); if(!playing) stillTimer.start();
        view->head=line->head=head; time->setText(stamp(head)+" / "+stamp(total())); line->update(); view->update();
        if(doc.clips.isEmpty()) return;
        int i=0; while(i<doc.clips.size()-1&&head>=startOf(i)+lenOf(i)) i++;
        bool fresh=i!=current; current=i; const Clip &c=doc.clips[i]; view->look=c; player.setPlaybackRate(c.speed);
        if(c.image){ if(fresh){ player.stop(); view->frame=QImage(c.path); view->update(); } return; }
        QString proxy=needsProxy(c)?cache.filePath(proxyName(c)):QString(); bool ready=!proxy.isEmpty()&&QFile::exists(proxy);
        if(ready){ Clip &k=view->look; k.filter=k.bright=k.contrast=k.sat=0; }
        base=ready?0:c.in; pending=base+qint64(qBound<qint64>(0,head-startOf(i),lenOf(i))*c.speed);
        QUrl u=QUrl::fromLocalFile(ready?proxy:c.path);
        if(player.source()!=u){ player.setSource(u); return; }
        if(fresh||force){ player.setPosition(pending); if(playing) player.play(); else player.pause(); }
    }
    void syncSounds(bool force){
        for(int i=0;i<sounds.size();i++){ QMediaPlayer *m=sounds[i]; if(!m) continue; const Item &t=doc.items[i]; qint64 at=head-t.start;
            if(playing&&at>=0&&at<t.len){ m->audioOutput()->setVolume(float(qMin(1.0,gain(t.vol,t.fade,at,t.len))));
                if(force||m->playbackState()!=QMediaPlayer::PlayingState){ m->setPosition(t.in+at); m->play(); } }
            else m->pause(); }
    }
    void seek(qint64 t){ head=t; sync(true); syncSounds(true); }
    void tick(){
        qint64 dt=clock.restart(); if(!playing||current<0) return; const Clip &c=doc.clips[current];
        if(c.image) head+=dt;
        else { if(player.mediaStatus()==QMediaPlayer::LoadingMedia) return;
            qint64 p=player.position(); qint64 at=qint64(qMax<qint64>(0,p-base)/c.speed); head=startOf(current)+at;
            audio.setVolume(float(c.audio?qMin(1.0,gain(c.vol,c.fade,at,lenOf(current))):0.0));
            if(p>=base+(c.out-c.in)-20||player.mediaStatus()==QMediaPlayer::EndOfMedia) head=startOf(current)+lenOf(current); }
        if(head>=total()){ head=total(); playing=false; player.pause(); }
        sync(false); syncSounds(false);
    }
    void toggle(){ if(doc.clips.isEmpty()) return; playing=!playing; clock.restart();
        if(!playing){ player.pause(); syncSounds(false); stillTimer.start(); return; } seek(head>=total()-50?0:head); }
    QString probe(const QStringList &a){ QProcess p; p.start(tool("ffprobe"),a); p.waitForFinished(15000); return QString::fromUtf8(p.readAllStandardOutput()).trimmed(); }
    qint64 duration(const QString &f){ return qint64(probe({"-v","error","-show_entries","format=duration","-of","csv=p=0",f}).toDouble()*1000); }
    void addFile(const QString &f){
        QString x=QFileInfo(f).suffix().toLower();
        bool image=QStringList{"png","jpg","jpeg","bmp","webp"}.contains(x), sound=QStringList{"mp3","wav","m4a","aac","ogg","flac"}.contains(x);
        qint64 d=image?5000:duration(f);
        if(d<=0){ QMessageBox::warning(this,"خطأ","تعذرت قراءة الملف:\n"+f); return; }
        push();
        if(sound){ Item t; t.data=f; t.start=head; t.len=t.dur=d; doc.items.append(t); }
        else { bool a=!image&&!probe({"-v","error","-select_streams","a","-show_entries","stream=index","-of","csv=p=0",f}).isEmpty();
            doc.clips.append({f,0,d,d,a,image}); }
        changed();
    }
    void importFiles(){ for(const QString &f:QFileDialog::getOpenFileNames(this,"استيراد",{},"Media (*.mp4 *.mov *.mkv *.avi *.webm *.png *.jpg *.jpeg *.bmp *.webp *.mp3 *.wav *.m4a *.aac *.ogg *.flac)")){
        auto *it=new QListWidgetItem(QIcon(":/icons/play.png"),QFileInfo(f).fileName(),media); it->setData(Qt::UserRole,f); addFile(f); } }
    void split(){ for(int i=0;i<doc.clips.size();i++){ qint64 off=head-startOf(i);
        if(off>100&&off<lenOf(i)-100){ push(); Clip b=doc.clips[i]; if(b.image){ b.out=lenOf(i)-off; doc.clips[i].out=off; } else { b.in+=qint64(off*b.speed); doc.clips[i].out=b.in; } doc.clips.insert(i+1,b); changed(); return; } } }
    void remove(){ int i=line->sel; if(i<0) return; push(); if(line->track) doc.items.removeAt(i); else doc.clips.removeAt(i); line->sel=-1; changed(); }
    void detach(){ int i=line->sel; if(line->track||i<0||!doc.clips[i].audio) return; if(doc.clips[i].speed!=1||doc.clips[i].reverse){ QMessageBox::information(this,"فصل الصوت","أرجع السرعة إلى 1 وألغ العكس أولا"); return; } push(); const Clip &c=doc.clips[i];
        Item t; t.data=c.path; t.start=startOf(i); t.in=c.in; t.len=lenOf(i); t.dur=c.dur; t.vol=c.vol; doc.items.append(t); doc.clips[i].audio=false; changed(); }
    void step(QList<Doc> &from,QList<Doc> &to){ if(from.isEmpty()) return; to.append(doc); doc=from.takeLast(); line->sel=-1; changed(); }
    void record(){
        if(rec.recorderState()!=QMediaRecorder::StoppedState){ rec.stop(); return; }
        QString dir=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/MontajStudio"; QDir().mkpath(dir);
        rec.setOutputLocation(QUrl::fromLocalFile(dir+"/voice_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss")+".wav"));
        playing=false; player.pause(); syncSounds(false); recStart=head; rec.record();
    }
    void mark(){ push(); for(int i=0;i<doc.marks.size();i++) if(qAbs(doc.marks[i]-head)<150){ doc.marks.removeAt(i); line->update(); return; } doc.marks.append(head); line->update(); }
    void addText(){ push(); Item t; t.text=true; t.data="نص جديد"; t.start=head; doc.items.append(t); line->track=1; line->sel=doc.items.size()-1; changed(); properties(); }
    void addLayer(const QString &f){
        if(f.isEmpty()) return; Item t; t.layer=true; t.data=f; t.start=head; t.image=QStringList{"png","jpg","jpeg","bmp","webp"}.contains(QFileInfo(f).suffix().toLower());
        t.dur=t.image?3600000:duration(f); t.len=t.image?3000:t.dur; if(t.dur<=0) return;
        push(); doc.items.append(t); line->track=1; line->sel=doc.items.size()-1; changed();
    }
    void sticker(){
        QStringList names{"سهم","نجمة","دائرة","فقاعة كلام"}; bool ok=false; int n=names.indexOf(QInputDialog::getItem(this,"ملصق","اختر",names,0,false,&ok)); if(!ok||n<0) return;
        QImage m(512,512,QImage::Format_ARGB32); m.fill(Qt::transparent);
        { QPainter p(&m); p.setRenderHint(QPainter::Antialiasing); p.setPen(QPen(Qt::white,16,Qt::SolidLine,Qt::RoundCap,Qt::RoundJoin)); p.setBrush(QColor("#ff8a2a"));
          if(n==0) p.drawPolygon(QPolygon({{30,200},{280,200},{280,100},{480,256},{280,412},{280,312},{30,312}}));
          if(n==1) p.drawPolygon(QPolygon({{256,30},{310,190},{480,190},{342,292},{395,455},{256,355},{117,455},{170,292},{32,190},{202,190}}));
          if(n==2){ p.setBrush(Qt::NoBrush); p.setPen(QPen(QColor("#ff8a2a"),36)); p.drawEllipse(40,40,432,432); }
          if(n==3){ p.drawRoundedRect(30,60,452,300,90,90); p.drawPolygon(QPolygon({{140,355},{110,470},{240,355}})); } }
        QString dir=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/MontajStudio"; QDir().mkpath(dir);
        QString f=dir+"/sticker"+QString::number(n)+".png"; m.save(f); addLayer(f);
    }
    void layerDialog(int i){
        Item k=doc.items[i]; QDialog d(this); d.setWindowTitle("الطبقة"); auto *form=new QFormLayout(&d);
        auto num=[&](const char *label,double lo,double hi,double val){ auto *b=new QDoubleSpinBox; b->setRange(lo,hi); b->setValue(val); form->addRow(label,b); return b; };
        auto *sc=num("الحجم % من العرض",5,200,k.scale*100), *op=num("الشفافية الظاهرة %",0,100,k.opacity*100), *x=num("أفقي %",-100,100,k.ox*100), *y=num("عمودي %",-100,100,k.oy*100);
        auto *mv=new QCheckBox("إطارات مفتاحية: حرك إلى موضع النهاية"); mv->setChecked(k.move); form->addRow(mv);
        auto *ex=num("النهاية أفقي %",-100,100,k.ex*100), *ey=num("النهاية عمودي %",-100,100,k.ey*100);
        auto *bl=new QComboBox; bl->addItems({"عادي","Screen","Multiply"}); bl->setCurrentIndex(k.blend); form->addRow("وضع الدمج",bl);
        auto *an=new QComboBox; an->addItems({"بدون","تلاشي","انزلاق"}); an->setCurrentIndex(k.anim); form->addRow("الحركة",an);
        auto *cr=new QCheckBox("إزالة الخلفية الخضراء"); cr->setChecked(k.chroma); form->addRow(cr);
        auto *ci=new QCheckBox("قناع دائري"); ci->setChecked(k.circle); form->addRow(ci);
        auto *ok=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel); form->addRow(ok);
        connect(ok,&QDialogButtonBox::accepted,&d,&QDialog::accept); connect(ok,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        if(d.exec()!=QDialog::Accepted) return;
        k.scale=sc->value()/100; k.opacity=op->value()/100; k.ox=x->value()/100; k.oy=y->value()/100; k.move=mv->isChecked(); k.ex=ex->value()/100; k.ey=ey->value()/100;
        k.blend=bl->currentIndex(); k.anim=an->currentIndex(); k.chroma=cr->isChecked(); k.circle=ci->isChecked();
        push(); doc.items[i]=k; changed();
    }
    void properties(){
        int i=line->sel; if(i<0) return; if(line->track&&doc.items[i].layer){ layerDialog(i); return; } bool text=line->track&&doc.items[i].text;
        QDialog d(this); d.setWindowTitle("خصائص"); auto *form=new QFormLayout(&d);
        auto *body=new QPlainTextEdit; auto *font=new QFontComboBox; auto *size=new QSpinBox; size->setRange(10,300);
        auto *place=new QComboBox; place->addItems({"أعلى","وسط","أسفل"}); auto *box=new QCheckBox("خلفية للنص"); auto *anim=new QComboBox; anim->addItems({"بدون","تلاشي","انزلاق من الأسفل"}); auto *noise=new QCheckBox("تقليل الضجيج (يظهر بعد التصدير)"); auto *color=new QPushButton("اللون");
        auto *vol=new QSpinBox; vol->setRange(0,200); vol->setSuffix(" %"); auto *fade=new QDoubleSpinBox; fade->setRange(0,10); fade->setSuffix(" s");
        QString chosen;
        if(text){ const Item &t=doc.items[i]; body->setPlainText(t.data); font->setCurrentFont(QFont(t.font)); size->setValue(t.size); place->setCurrentIndex(t.pos); box->setChecked(t.box); chosen=t.color; anim->setCurrentIndex(t.anim);
            form->addRow("النص",body); form->addRow("الخط",font); form->addRow("الحجم",size); form->addRow("الموضع",place); form->addRow(box); form->addRow("الحركة",anim); form->addRow(color);
            connect(color,&QPushButton::clicked,&d,[&]{ QColor c=QColorDialog::getColor(QColor(chosen),&d); if(c.isValid()) chosen=c.name(); }); }
        else { double v=line->track?doc.items[i].vol:doc.clips[i].vol, f=line->track?doc.items[i].fade:doc.clips[i].fade;
            vol->setValue(qRound(v*100)); fade->setValue(f); form->addRow("مستوى الصوت",vol); form->addRow("تلاشي الصوت",fade); noise->setChecked(line->track?doc.items[i].denoise:doc.clips[i].denoise); form->addRow(noise); }
        auto *ok=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel); form->addRow(ok);
        connect(ok,&QDialogButtonBox::accepted,&d,&QDialog::accept); connect(ok,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        if(d.exec()!=QDialog::Accepted) return; push();
        if(text){ Item &t=doc.items[i]; t.data=body->toPlainText(); t.font=font->currentFont().family(); t.size=size->value(); t.pos=place->currentIndex(); t.box=box->isChecked(); t.color=chosen; t.anim=anim->currentIndex(); }
        else if(line->track){ doc.items[i].vol=vol->value()/100.0; doc.items[i].fade=fade->value(); doc.items[i].denoise=noise->isChecked(); }
        else { doc.clips[i].vol=vol->value()/100.0; doc.clips[i].fade=fade->value(); doc.clips[i].denoise=noise->isChecked(); }
        changed();
    }
    void picture(){
        int i=line->sel; if(line->track||i<0) return; Clip k=doc.clips[i];
        QDialog d(this); d.setWindowTitle("الصورة والسرعة"); auto *form=new QFormLayout(&d);
        auto num=[&](const char *label,double lo,double hi,double val){ auto *b=new QDoubleSpinBox; b->setRange(lo,hi); b->setValue(val); form->addRow(label,b); return b; };
        auto *zoom=num("التحجيم %",10,400,k.zoom*100), *x=num("أفقي %",-100,100,k.x*100), *y=num("عمودي %",-100,100,k.y*100), *crop=num("اقتصاص الأطراف %",0,45,k.crop*100),
             *speed=num("السرعة",0.5,4,k.speed), *br=num("السطوع",-100,100,k.bright), *ct=num("التباين",-100,100,k.contrast), *st=num("التشبع",-100,100,k.sat);
        speed->setSingleStep(0.25);
        auto *c1=num("منحنى: الظلال",-20,20,k.c1), *c2=num("منحنى: الوسط",-20,20,k.c2), *c3=num("منحنى: الإضاءة",-20,20,k.c3);
        auto *hc=new QComboBox; hc->addItems({"الأحمر","الأصفر","الأخضر","السماوي","الأزرق","الأرجواني"}); hc->setCurrentIndex(k.hc); form->addRow("HSL: اللون",hc);
        auto *hu=num("HSL: الصبغة",-180,180,k.hue), *hs=num("HSL: التشبع",-100,100,k.hsat), *hl=num("HSL: الإضاءة",-100,100,k.hlight);
        auto *eff=new QComboBox; eff->addItems({"بدون","ضبابي","تعتيم الأطراف","تحبيب قديم","ألوان معكوسة","زيادة الحدة"}); eff->setCurrentIndex(k.effect); form->addRow("مؤثر",eff);
        auto *tr=new QComboBox; tr->addItems({"بدون","تلاشي أسود","وميض أبيض"}); tr->setCurrentIndex(k.trans); form->addRow("انتقال من المقطع السابق",tr);
        auto *rot=new QComboBox; rot->addItems({"0","90","180","270"}); rot->setCurrentIndex(k.rot); form->addRow("تدوير",rot);
        auto *fil=new QComboBox; fil->addItems({"بدون","أبيض وأسود","دافئ","بارد","حيوي","باهت"}); fil->setCurrentIndex(k.filter); form->addRow("فلتر",fil);
        auto *flip=new QCheckBox("قلب أفقي"); flip->setChecked(k.flip); form->addRow(flip);
        auto *rev=new QCheckBox("عكس الفيديو (بعد التصدير، للمقاطع القصيرة)"); rev->setChecked(k.reverse); rev->setEnabled(!k.image); form->addRow(rev);
        auto *bg=new QPushButton("لون الخلفية"); auto *lut=new QPushButton("ملف LUT (بعد التصدير)"); auto *nolut=new QPushButton("إزالة LUT"); form->addRow(bg); form->addRow(lut,nolut);
        connect(bg,&QPushButton::clicked,&d,[&]{ QColor c=QColorDialog::getColor(QColor(k.bg),&d); if(c.isValid()) k.bg=c.name(); });
        connect(lut,&QPushButton::clicked,&d,[&]{ QString f=QFileDialog::getOpenFileName(&d,"LUT",{},"Cube (*.cube)"); if(!f.isEmpty()) k.lut=f; });
        connect(nolut,&QPushButton::clicked,&d,[&]{ k.lut.clear(); });
        auto *ok=new QDialogButtonBox(QDialogButtonBox::Ok|QDialogButtonBox::Cancel); form->addRow(ok);
        connect(ok,&QDialogButtonBox::accepted,&d,&QDialog::accept); connect(ok,&QDialogButtonBox::rejected,&d,&QDialog::reject);
        if(d.exec()!=QDialog::Accepted) return;
        k.zoom=zoom->value()/100; k.x=x->value()/100; k.y=y->value()/100; k.crop=crop->value()/100; k.speed=k.image?1:speed->value();
        k.bright=int(br->value()); k.contrast=int(ct->value()); k.sat=int(st->value()); k.rot=rot->currentIndex(); k.filter=fil->currentIndex(); k.flip=flip->isChecked(); k.reverse=rev->isChecked(); k.effect=eff->currentIndex(); k.trans=tr->currentIndex();
        k.c1=int(c1->value()); k.c2=int(c2->value()); k.c3=int(c3->value()); k.hc=hc->currentIndex(); k.hue=int(hu->value()); k.hsat=int(hs->value()); k.hlight=int(hl->value());
        push(); doc.clips[i]=k; changed();
    }
    void speedCurve(){
        int i=line->sel; if(line->track||i<0) return; Clip c=doc.clips[i];
        if(c.image||c.out-c.in<1000){ QMessageBox::information(this,"سرعة منحنية","اختر مقطع فيديو مدته ثانية على الأقل"); return; }
        QStringList names{"تسارع","تباطؤ","بطء في الوسط","سرعة في الوسط"}; bool ok=false;
        int n=names.indexOf(QInputDialog::getItem(this,"سرعة منحنية","النمط",names,0,false,&ok)); if(!ok||n<0) return;
        static const double v[4][5]={{0.5,0.75,1,1.5,2},{2,1.5,1,0.75,0.5},{2,1,0.5,1,2},{0.5,1,2.5,1,0.5}};
        push(); doc.clips.removeAt(i); qint64 step=(c.out-c.in)/5;
        for(int k=0;k<5;k++){ Clip b=c; b.in=c.in+k*step; b.out=k==4?c.out:b.in+step; b.speed=v[n][c.reverse?4-k:k]; doc.clips.insert(i+(c.reverse?0:k),b); }
        changed();
    }
    void freeze(){
        int i=0; while(i<doc.clips.size()&&head>=startOf(i)+lenOf(i)) i++;
        if(i>=doc.clips.size()||doc.clips[i].image) return;
        Clip c=doc.clips[i]; qint64 off=head-startOf(i), src=c.in+qint64(off*c.speed);
        QString dir=QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation)+"/MontajStudio"; QDir().mkpath(dir);
        QString png=dir+"/freeze_"+QDateTime::currentDateTime().toString("yyyyMMdd_HHmmss_zzz")+".png";
        QProcess p; p.start(tool("ffmpeg"),{"-y","-ss",sec(src),"-i",c.path,"-frames:v","1",png}); p.waitForFinished(30000);
        if(!QFile::exists(png)) return;
        push(); Clip f=c; f.path=png; f.image=true; f.audio=false; f.reverse=false; f.speed=1; f.in=0; f.out=f.dur=3000;
        int at=i;
        if(off>100&&off<lenOf(i)-100){ Clip b=c; b.in=src; doc.clips[i].out=src; doc.clips.insert(i+1,b); at=i+1; }
        else if(off>=lenOf(i)-100) at=i+1;
        doc.clips.insert(at,f); changed();
    }
    void importSrt(){
        QString f=QFileDialog::getOpenFileName(this,"ترجمة",{},"SRT (*.srt)"); QFile s(f); if(f.isEmpty()||!s.open(QIODevice::ReadOnly)) return;
        QString all=QString::fromUtf8(s.readAll()).remove('\r').remove(QChar(0xFEFF));
        static const QRegularExpression re("(\\d+):(\\d+):(\\d+)[,.](\\d+) --> (\\d+):(\\d+):(\\d+)[,.](\\d+)[^\\n]*\\n(.*?)(?=\\n\\n|\\z)",QRegularExpression::DotMatchesEverythingOption);
        push(); auto it=re.globalMatch(all);
        while(it.hasNext()){ auto m=it.next(); auto ms=[&](int k){ return ((m.captured(k).toLongLong()*60+m.captured(k+1).toLongLong())*60+m.captured(k+2).toLongLong())*1000+m.captured(k+3).toLongLong(); };
            Item t; t.text=true; t.data=m.captured(9).trimmed(); t.start=ms(1); t.len=qMax<qint64>(100,ms(5)-ms(1)); t.size=48; t.box=true; doc.items.append(t); }
        changed();
    }
    void write(const QString &f){ QJsonArray a,b;
        for(auto &c:doc.clips) a.append(QJsonObject{{"path",c.path},{"in",double(c.in)},{"out",double(c.out)},{"dur",double(c.dur)},{"audio",c.audio},{"image",c.image},{"vol",c.vol},{"fade",c.fade},{"denoise",c.denoise},{"speed",c.speed},{"zoom",c.zoom},{"x",c.x},{"y",c.y},{"crop",c.crop},{"rot",c.rot},{"filter",c.filter},{"bright",c.bright},{"contrast",c.contrast},{"sat",c.sat},{"flip",c.flip},{"reverse",c.reverse},{"lut",c.lut},{"bg",c.bg},{"c1",c.c1},{"c2",c.c2},{"c3",c.c3},{"hc",c.hc},{"hue",c.hue},{"hsat",c.hsat},{"hlight",c.hlight},{"effect",c.effect},{"trans",c.trans}});
        for(auto &t:doc.items) b.append(QJsonObject{{"text",t.text},{"data",t.data},{"font",t.font},{"color",t.color},{"start",double(t.start)},{"in",double(t.in)},{"len",double(t.len)},{"dur",double(t.dur)},{"vol",t.vol},{"fade",t.fade},{"size",t.size},{"pos",t.pos},{"box",t.box},{"anim",t.anim},{"denoise",t.denoise},{"layer",t.layer},{"image",t.image},{"move",t.move},{"chroma",t.chroma},{"circle",t.circle},{"ox",t.ox},{"oy",t.oy},{"ex",t.ex},{"ey",t.ey},{"scale",t.scale},{"opacity",t.opacity},{"blend",t.blend}});
        QJsonArray marks; for(qint64 m:doc.marks) marks.append(double(m));
        QSaveFile s(f); if(s.open(QIODevice::WriteOnly)){ s.write(QJsonDocument(QJsonObject{{"clips",a},{"items",b},{"marks",marks}}).toJson()); s.commit(); } }
    void read(const QString &f){ QFile s(f); if(!s.open(QIODevice::ReadOnly)) return; auto j=QJsonDocument::fromJson(s.readAll()); push(); doc=Doc();
        QJsonArray a=j.isArray()?j.array():j.object()["clips"].toArray();
        for(auto v:a){ auto o=v.toObject(); qint64 out=qint64(o["out"].toDouble()); doc.clips.append({o["path"].toString(),qint64(o["in"].toDouble()),out,qint64(o["dur"].toDouble(out)),o["audio"].toBool(),o["image"].toBool(),o["vol"].toDouble(1),o["fade"].toDouble(),o["denoise"].toBool()}); Clip &k=doc.clips.last();
            k.speed=o["speed"].toDouble(1); k.zoom=o["zoom"].toDouble(1); k.x=o["x"].toDouble(); k.y=o["y"].toDouble(); k.crop=o["crop"].toDouble(); k.rot=o["rot"].toInt(); k.filter=o["filter"].toInt();
            k.bright=o["bright"].toInt(); k.contrast=o["contrast"].toInt(); k.sat=o["sat"].toInt(); k.flip=o["flip"].toBool(); k.reverse=o["reverse"].toBool(); k.lut=o["lut"].toString(); k.bg=o["bg"].toString("#000000");
            k.c1=o["c1"].toInt(); k.c2=o["c2"].toInt(); k.c3=o["c3"].toInt(); k.hc=o["hc"].toInt(); k.hue=o["hue"].toInt(); k.hsat=o["hsat"].toInt(); k.hlight=o["hlight"].toInt(); k.effect=o["effect"].toInt(); k.trans=o["trans"].toInt(); }
        for(auto v:j.object()["items"].toArray()){ auto o=v.toObject(); doc.items.append({o["text"].toBool(),o["data"].toString(),o["font"].toString(),o["color"].toString(),qint64(o["start"].toDouble()),qint64(o["in"].toDouble()),qint64(o["len"].toDouble()),qint64(o["dur"].toDouble()),o["vol"].toDouble(1),o["fade"].toDouble(),o["size"].toInt(64),o["pos"].toInt(2),o["box"].toBool(),o["anim"].toInt(),o["denoise"].toBool()}); Item &t=doc.items.last(); t.layer=o["layer"].toBool(); t.image=o["image"].toBool(); t.move=o["move"].toBool(); t.chroma=o["chroma"].toBool(); t.circle=o["circle"].toBool();
            t.ox=o["ox"].toDouble(); t.oy=o["oy"].toDouble(); t.ex=o["ex"].toDouble(); t.ey=o["ey"].toDouble(); t.scale=o["scale"].toDouble(0.4); t.opacity=o["opacity"].toDouble(1); t.blend=o["blend"].toInt(); }
        for(auto v:j.object()["marks"].toArray()) doc.marks.append(qint64(v.toDouble()));
        changed(); }
    void watch(const QString &f){
        QDialog d(this); d.setWindowTitle("معاينة دقيقة"); d.resize(900,600); auto *l=new QVBoxLayout(&d); auto *v=new QVideoWidget; l->addWidget(v,1);
        auto *again=new QPushButton("إعادة التشغيل"); l->addWidget(again);
        QMediaPlayer m; QAudioOutput a; m.setAudioOutput(&a); m.setVideoOutput(v); m.setSource(QUrl::fromLocalFile(f));
        connect(again,&QPushButton::clicked,&d,[&]{ m.setPosition(0); m.play(); }); m.play(); d.exec(); m.stop();
    }
    void render(bool preview){
        if(doc.clips.isEmpty()) return;
        playing=false; player.pause(); syncSounds(false);
        QString out=preview?QDir::temp().filePath("montaj_preview.mp4"):QFileDialog::getSaveFileName(this,"تصدير","video.mp4","MP4 (*.mp4)"); if(out.isEmpty()) return;
        for(auto &c:doc.clips) if(QFileInfo(c.path)==QFileInfo(out)){ QMessageBox::warning(this,"خطأ","اختر اسما مختلفا"); return; }
        for(auto &t:doc.items) if(!t.text&&QFileInfo(t.data)==QFileInfo(out)){ QMessageBox::warning(this,"خطأ","اختر اسما مختلفا"); return; }
        QSize s=preview?view->out/2:view->out; QStringList args{"-y"}; QString g,joins,mix; int n=0; QTemporaryDir tmp;
        auto afx=[](double vol,double fade,qint64 len,bool denoise){ QString r=QString(denoise?"afftdn,volume=%1":"volume=%1").arg(vol); double f=qMin(fade,len/2000.0);
            if(f>0) r+=QString(",afade=t=in:d=%1,afade=t=out:st=%2:d=%1").arg(f).arg(len/1000.0-f); return r; };
        for(int i=0;i<doc.clips.size();i++,n++){ const Clip &c=doc.clips[i]; QString len=sec(lenOf(i)), k=QString::number(n);
            if(c.image) args<<"-loop"<<"1"<<"-framerate"<<fps->currentText(); else args<<"-ss"<<sec(c.in);
            args<<"-t"<<(c.image?len:sec(c.out-c.in))<<"-i"<<c.path;
            QString lut; if(!c.lut.isEmpty()&&QFile::copy(c.lut,tmp.filePath("lut"+k+".cube"))) lut="lut"+k+".cube";
            QStringList fx=lookFilters(c,s,lut,tmp.path());
            if(c.reverse) fx<<"reverse";
            fx<<QString("setpts=(PTS-STARTPTS)/%1").arg(c.speed)<<"fps="+fps->currentText();
            QString veil; auto color=[](int t){ return QString(t==1?"black":"white"); };
            if(c.trans) veil+=",fade=t=in:st=0:d=0.5:color="+color(c.trans);
            if(i+1<doc.clips.size()&&doc.clips[i+1].trans) veil+=",fade=t=out:st="+sec(qMax<qint64>(0,lenOf(i)-500))+":d=0.5:color="+color(doc.clips[i+1].trans);
            g+=QString("[%1:v]%2[fg%1];color=c=0x%3:s=%4x%5:r=%6:d=%7[bg%1];").arg(k,fx.join(","),c.bg.mid(1)).arg(s.width()).arg(s.height()).arg(fps->currentText(),len);
            g+=QString("[bg%1][fg%1]overlay=x=(W-w)/2+(%2):y=(H-h)/2+(%3),setsar=1,format=yuv420p%5,trim=duration=%4,setpts=PTS-STARTPTS[v%1];").arg(k).arg(int(c.x*s.width())).arg(int(c.y*s.height())).arg(len,veil);
            QString tempo=c.reverse?"areverse,":""; if(c.speed!=1) tempo+=QString("atempo=%1,").arg(c.speed);
            g+=c.audio?QString("[%1:a]aresample=48000,aformat=channel_layouts=stereo,%4%2,apad,atrim=duration=%3[a%1];").arg(k,afx(c.vol,c.fade,lenOf(i),c.denoise),len,tempo):QString("anullsrc=r=48000:cl=stereo,atrim=duration=%1[a%2];").arg(len,k);
            joins+=QString("[v%1][a%1]").arg(k); }
        g+=joins+QString("concat=n=%1:v=1:a=1[base][main]").arg(doc.clips.size());
        QString v="base"; int sounds_=0;
        QList<Item> ordered=doc.items; std::stable_sort(ordered.begin(),ordered.end(),[](const Item &a,const Item &b){ return a.layer&&!b.layer; });
        for(const Item &t:ordered){
            if(t.start>=total()) continue; QString k=QString::number(n);
            if(t.layer){
                if(t.image) args<<"-loop"<<"1"<<"-framerate"<<fps->currentText(); else args<<"-ss"<<sec(t.in);
                args<<"-t"<<sec(t.len)<<"-i"<<t.data;
                QString st=sec(t.start), d=sec(qMax<qint64>(1,qMin<qint64>(500,t.len/2)));
                QString f=QString("[%1:v]scale=%2:-2,format=rgba").arg(k).arg(int(s.width()*t.scale)/2*2);
                if(t.chroma) f+=",chromakey=0x00ff00:0.3:0.1,format=rgba";
                if(t.circle) f+=",geq=r='r(X,Y)':g='g(X,Y)':b='b(X,Y)':a='alpha(X,Y)*lte(pow((X-W/2)/(W/2),2)+pow((Y-H/2)/(H/2),2),1)'";
                f+=QString(",colorchannelmixer=aa=%1,setpts=PTS-STARTPTS+%2/TB").arg(t.opacity).arg(st);
                if(t.anim==1) f+=QString(",fade=t=in:st=%1:d=%2:alpha=1,fade=t=out:st=%3:d=%2:alpha=1").arg(st,d,sec(t.start+t.len-qMin<qint64>(500,t.len/2)));
                g+=";"+f+"[l"+k+"]";
                QString prog=t.move?QString("clip((t-%1)/%2,0,1)").arg(st,sec(t.len)):QString("0");
                QString x=QString("(W-w)/2+W*(%1+(%2)*%3)").arg(t.ox).arg(t.ex-t.ox).arg(prog), y=QString("(H-h)/2+H*(%1+(%2)*%3)").arg(t.oy).arg(t.ey-t.oy).arg(prog);
                if(t.anim==2) y+=QString("+H*0.08*max(0,1-(t-%1)/%2)").arg(st,d);
                QString place="overlay=x='"+x+"':y='"+y+"':eof_action=pass:enable='between(t,"+st+","+sec(t.start+t.len)+")'";
                if(!t.blend) g+=";["+v+"][l"+k+"]"+place+"[o"+k+"]";
                else g+=QString(";color=c=%1:s=%2x%3:r=%4:d=%5[cv%6];[cv%6][l%6]%7,format=gbrp[full%6];[%8]format=gbrp[bs%6];[full%6][bs%6]blend=all_mode=%9,format=yuv420p[o%6]")
                    .arg(t.blend==1?"black":"white").arg(s.width()).arg(s.height()).arg(fps->currentText(),sec(total()),k,place,v,t.blend==1?"screen":"multiply");
                v="o"+k; }
            else if(t.text){ QImage img(s,QImage::Format_ARGB32_Premultiplied); img.fill(Qt::transparent); { QPainter p(&img); paintText(p,s,t); }
                QString png=tmp.filePath(k+".png"); img.save(png);
                if(t.anim) args<<"-loop"<<"1"<<"-framerate"<<fps->currentText()<<"-t"<<sec(t.start+t.len);
                args<<"-i"<<png;
                QString in="["+k+":v]", y="0", st=sec(t.start); qint64 d=qMax<qint64>(1,qMin<qint64>(500,t.len/2));
                if(t.anim==1){ g+=QString(";%1format=rgba,fade=t=in:st=%2:d=%3:alpha=1,fade=t=out:st=%4:d=%3:alpha=1[t%5]").arg(in,st,sec(d),sec(t.start+t.len-d),k); in="[t"+k+"]"; }
                if(t.anim==2) y=QString("'%1*max(0,1-(t-%2)/%3)'").arg(s.height()*0.08).arg(st,sec(d));
                g+=";["+v+"]"+in+"overlay=x=0:y="+y+":enable='between(t,"+st+","+sec(t.start+t.len)+")'[o"+k+"]"; v="o"+k; }
            else { args<<"-ss"<<sec(t.in)<<"-t"<<sec(t.len)<<"-i"<<t.data;
                g+=QString(";[%1:a]aresample=48000,aformat=channel_layouts=stereo,%2,adelay=%3:all=1[m%1]").arg(k,afx(t.vol,t.fade,t.len,t.denoise)).arg(t.start); mix+="[m"+k+"]"; sounds_++; }
            n++; }
        QString a="main"; if(sounds_){ g+=QString(";[main]%1amix=inputs=%2:duration=first:normalize=0[mixed]").arg(mix).arg(sounds_+1); a="mixed"; }
        args<<"-filter_complex"<<g<<"-map"<<"["+v+"]"<<"-map"<<"["+a+"]"<<"-c:v"<<"libx264"<<"-pix_fmt"<<"yuv420p"<<"-crf"<<(preview?QString("28"):quality->currentData().toString())<<"-c:a"<<"aac"<<"-v"<<"error"<<out;
        QProcess p; p.setWorkingDirectory(tmp.path()); QProgressDialog dlg(preview?"جاري تجهيز المعاينة...":"جاري التصدير...","إلغاء",0,0,this); dlg.setWindowModality(Qt::WindowModal);
        QEventLoop loop; connect(&p,&QProcess::finished,&loop,&QEventLoop::quit); connect(&p,&QProcess::errorOccurred,&loop,&QEventLoop::quit);
        connect(&dlg,&QProgressDialog::canceled,&p,&QProcess::kill);
        p.start(tool("ffmpeg"),args); dlg.show(); if(p.state()!=QProcess::NotRunning) loop.exec();
        bool cancel=dlg.wasCanceled(); dlg.reset(); if(cancel) return;
        bool ok=p.error()!=QProcess::FailedToStart&&p.exitStatus()==QProcess::NormalExit&&p.exitCode()==0;
        if(preview&&ok){ watch(out); return; }
        QMessageBox::information(this,"التصدير",ok?QString("تم التصدير بنجاح"):"فشل التصدير:\n"+QString::fromUtf8(p.readAllStandardError()).right(800));
    }
public:
    Window(){
        setWindowTitle("Montaj Studio"); resize(1280,760);
        view->doc=line->doc=&doc; player.setAudioOutput(&audio); player.setVideoSink(&sink);
        QToolBar *bar=nullptr; auto newRow=[&]{ bar=addToolBar("tools"); bar->setMovable(false); bar->setToolButtonStyle(Qt::ToolButtonTextBesideIcon); bar->setIconSize(QSize(20,20)); }; newRow();
        auto act=[&](const char *icon,const QString &text,QKeySequence key,std::function<void()> f){ auto *a=bar->addAction(QIcon(QString(":/icons/%1.png").arg(icon)),text); a->setShortcut(key); connect(a,&QAction::triggered,this,f); };
        act("import","استيراد",QKeySequence("Ctrl+I"),[this]{importFiles();});
        act("open","فتح",QKeySequence::Open,[this]{ QString f=QFileDialog::getOpenFileName(this,"فتح",{},"Project (*.mnt)"); if(!f.isEmpty()) read(f); });
        act("save","حفظ",QKeySequence::Save,[this]{ QString f=QFileDialog::getSaveFileName(this,"حفظ","project.mnt","Project (*.mnt)"); if(!f.isEmpty()) write(f); });
        act("play","تشغيل",QKeySequence(Qt::Key_Space),[this]{toggle();});
        act("split","تقسيم",QKeySequence("Ctrl+B"),[this]{split();});
        act("delete","حذف",QKeySequence::Delete,[this]{remove();});
        act("undo","تراجع",QKeySequence::Undo,[this]{step(undoS,redoS);});
        act("redo","إعادة",QKeySequence::Redo,[this]{step(redoS,undoS);});
        addToolBarBreak(); newRow();
        act("app","نص",QKeySequence("Ctrl+T"),[this]{addText();});
        act("open","ترجمة SRT",QKeySequence(),[this]{importSrt();});
        act("split","فصل الصوت",QKeySequence(),[this]{detach();});
        act("save","خصائص",QKeySequence("Ctrl+P"),[this]{properties();});
        act("play","تسجيل صوت",QKeySequence("Ctrl+R"),[this]{record();});
        act("split","علامة إيقاع",QKeySequence("M"),[this]{mark();});
        act("app","الصورة والسرعة",QKeySequence("Ctrl+U"),[this]{picture();});
        act("save","تجميد إطار",QKeySequence("Ctrl+G"),[this]{freeze();});
        act("import","طبقة",QKeySequence("Ctrl+L"),[this]{ addLayer(QFileDialog::getOpenFileName(this,"طبقة",{},"Media (*.mp4 *.mov *.mkv *.webm *.png *.jpg *.jpeg *.webp)")); });
        act("app","ملصق",QKeySequence(),[this]{sticker();});
        act("export","تصدير",QKeySequence("Ctrl+E"),[this]{render(false);});
        act("play","معاينة دقيقة",QKeySequence("Ctrl+Return"),[this]{render(true);});
        act("split","سرعة منحنية",QKeySequence(),[this]{speedCurve();});
        aspect->addItem("16:9",QSize(1920,1080)); aspect->addItem("9:16",QSize(1080,1920)); aspect->addItem("1:1",QSize(1080,1080));
        quality->addItem("جودة عالية",18); quality->addItem("متوسطة",23); quality->addItem("خفيفة",28);
        fps->addItems({"30","24","60"});
        addToolBarBreak(); newRow(); for(auto *c:{aspect,quality,fps}) bar->addWidget(c);
        connect(aspect,&QComboBox::currentIndexChanged,this,[this]{ view->out=aspect->currentData().toSize(); view->update(); });
        auto *top=new QSplitter; top->addWidget(media); top->addWidget(view); top->setSizes({260,900});
        auto *area=new QScrollArea; area->setLayoutDirection(Qt::LeftToRight); area->setWidget(line); area->setWidgetResizable(true); area->setFixedHeight(210);
        auto *w=new QWidget; auto *l=new QVBoxLayout(w); l->addWidget(top,1); l->addWidget(time); l->addWidget(area); setCentralWidget(w);
        line->seek=[this](qint64 t){ playing=false; player.pause(); seek(qBound<qint64>(0,t,total())); };
        line->push=[this]{ push(); }; line->changed=[this]{ changed(); };
        connect(media,&QListWidget::itemDoubleClicked,this,[this](QListWidgetItem *it){ addFile(it->data(Qt::UserRole).toString()); });
        connect(&sink,&QVideoSink::videoFrameChanged,this,[this](const QVideoFrame &f){ if(current>=0&&current<doc.clips.size()&&!doc.clips[current].image&&f.isValid()){ view->frame=f.toImage(); view->update(); } });
        connect(&player,&QMediaPlayer::mediaStatusChanged,this,[this](QMediaPlayer::MediaStatus s){ if(s==QMediaPlayer::LoadedMedia&&current>=0){ player.setPosition(pending); if(playing) player.play(); else player.pause(); } });
        auto *tk=new QTimer(this); connect(tk,&QTimer::timeout,this,[this]{ tick(); }); tk->start(30);
        auto *t=new QTimer(this); connect(t,&QTimer::timeout,this,[this]{ if(!doc.clips.isEmpty()||!doc.items.isEmpty()) write(autosave()); }); t->start(30000);
        capture.setAudioInput(&mic); capture.setRecorder(&rec); rec.setMediaFormat(QMediaFormat(QMediaFormat::Wave));
        connect(&rec,&QMediaRecorder::recorderStateChanged,this,[this](QMediaRecorder::RecorderState st){
            if(st==QMediaRecorder::RecordingState){ statusBar()->showMessage("جاري التسجيل... اضغط (تسجيل صوت) للإيقاف"); return; }
            if(st==QMediaRecorder::StoppedState){ statusBar()->clearMessage(); QString f=rec.actualLocation().toLocalFile(); head=recStart; if(QFileInfo(f).size()>0) addFile(f); } });
        connect(&rec,&QMediaRecorder::errorOccurred,this,[this](QMediaRecorder::Error,const QString &m){ QMessageBox::warning(this,"المايكروفون",m); });
        stillTimer.setSingleShot(true); stillTimer.setInterval(250); connect(&stillTimer,&QTimer::timeout,this,[this]{ exactFrame(); });
        connect(&still,&QProcess::finished,this,[this](int code){ if(code==0&&!playing&&still.property("at").toLongLong()==head){ view->exact=QImage(stillDir.filePath("still.png")); view->update(); } });
        connect(&builder,&QProcess::finished,this,[this](int code){
            QString part=cache.filePath("part_"+building);
            if(code==0&&QFile::rename(part,cache.filePath(building))){ if(!playing){ if(building.endsWith(".wav")) changed(); else { current=-1; sync(true); } } }
            else { failed.insert(building); QFile::remove(part); }
            buildNext(); });
        changed();
        if(QFile::exists(autosave())&&QMessageBox::question(this,"استرجاع","استرجاع آخر مشروع محفوظ تلقائيا؟")==QMessageBox::Yes) read(autosave());
    }
};

int main(int argc,char **argv){
    QApplication a(argc,argv); a.setApplicationName("MontajStudio"); a.setStyle("Fusion");
    a.setLayoutDirection(Qt::RightToLeft); a.setWindowIcon(QIcon(":/icons/app.png"));
    a.setStyleSheet("QWidget{background:#141c34;color:#ecf0f8;font-size:13px} QToolButton{padding:5px} QToolButton:hover,QComboBox:hover,QPushButton{background:#26406e} QListWidget{background:#0f1529}");
    Window w; w.show(); return a.exec();
}
