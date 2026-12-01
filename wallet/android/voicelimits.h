#pragma once
#include <QByteArray>
#include <QString>
#include <QtGlobal>
namespace cath_voice {
constexpr qsizetype MaxRecordingBytes=256000;
constexpr qsizetype MaxMp3Bytes=512000;
inline qsizetype maxBytes(const QString &format) {
    return format=="mp3" ? MaxMp3Bytes : MaxRecordingBytes;
}
constexpr qint64 MaxMilliseconds=30000;
inline int byte(const QByteArray &d, qsizetype i) {return static_cast<unsigned char>(d.at(i));}
inline bool allowedFormat(const QString &f) {return f=="ogg" || f=="m4a" || f=="mp3";}
// Count complete Layer III frames, not a user-editable metadata duration.
// Reject free-format, mixed sample-rate/version, malformed/truncated frames.
inline bool mp3Duration(const QByteArray &d, qint64 *durationMs=nullptr) {
    if (d.size()<=128 || d.size()>MaxMp3Bytes) return false;
    qsizetype p=0, end=d.size();
    if (d.startsWith("ID3")) {
        if (d.size()<10 || byte(d,3)<2 || byte(d,3)>4 || byte(d,4)==255) return false;
        int n=0;
        for (int i=6;i<10;++i) {
            if (byte(d,i)&128) return false;
            n=(n<<7)|byte(d,i);
        }
        p=10+qsizetype(n)+((byte(d,3)==4 && (byte(d,5)&16))?10:0);
        if (p>=end) return false;
    }
    if (end>=128 && d.mid(end-128,3)=="TAG") end-=128;
    static constexpr int br1[16]={0,32,40,48,56,64,80,96,112,128,160,192,224,256,320,0};
    static constexpr int br2[16]={0,8,16,24,32,40,48,56,64,80,96,112,128,144,160,0};
    static constexpr int rates[3]={44100,48000,32000};
    qint64 samples=0; int sampleRate=0, version=-1, frames=0;
    while (p<end) {
        if (end-p<4) return false;
        const int a=byte(d,p),b=byte(d,p+1),c=byte(d,p+2);
        if (a!=255 || (b&224)!=224 || ((b>>1)&3)!=1) return false;
        const int v=(b>>3)&3, si=(c>>2)&3, bi=(c>>4)&15;
        if (v==1 || si==3 || bi==0 || bi==15) return false;
        const int rate=rates[si]/(v==3?1:v==2?2:4);
        const int br=v==3?br1[bi]:br2[bi];
        const int len=(v==3?144000:72000)*br/rate+((c>>1)&1);
        if (len<4 || len>end-p) return false;
        if (frames && (rate!=sampleRate || v!=version)) return false;
        sampleRate=rate;version=v;++frames;
        samples+=v==3?1152:576;
        if (samples*1000>MaxMilliseconds*sampleRate) return false;
        p+=len;
    }
    if (!frames || !sampleRate) return false;
    if (durationMs) *durationMs=(samples*1000+sampleRate-1)/sampleRate;
    return true;
}
inline bool validMedia(const QByteArray &d,const QString &f) {
    if (d.size()<=128 || d.size()>maxBytes(f)) return false;
    if (f=="mp3") return mp3Duration(d);
    return (f=="ogg" && d.startsWith("OggS")) || (f=="m4a" && d.mid(4,4)=="ftyp");
}
}
