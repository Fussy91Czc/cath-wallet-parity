#include "../voicelimits.h"
#include <QCoreApplication>
#include <QDebug>
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    bool ok=true;
    auto check=[&](bool v,const char *label) {if(!v)qCritical()<<label;ok&=v;};
    QByteArray frame(208,'\0');frame[0]=char(0xff);frame[1]=char(0xfb);frame[2]=char(0x50);frame[3]=0;
    const auto near=frame.repeated(1148);
    qint64 duration=-1;
    check(cath_voice::mp3Duration(near,&duration) && duration<=30000,"30s frame boundary");
    check(!cath_voice::mp3Duration(frame.repeated(1149)),"Over 30 seconds accepted");
    // MPEG-1 Layer III, 256 kbps at 48 kHz: 768 bytes per frame.
    QByteArray big(768,'\0');big[0]=char(0xff);big[1]=char(0xfb);big[2]=char(0xd4);big[3]=0;
    check(cath_voice::mp3Duration(big.repeated(666)),"Valid 511488-byte file rejected");
    check(!cath_voice::mp3Duration(big.repeated(667)),"Over 512000 bytes accepted");
    check(!cath_voice::mp3Duration(near.chopped(1)),"Truncated MP3 accepted");
    QByteArray tag("ID3",3);tag.append(char(4));tag.append(char(0));tag.append(char(0));tag.append(QByteArray(4,'\0'));
    check(cath_voice::mp3Duration(tag+frame.repeated(2)),"ID3v2 valid input rejected");
    check(!cath_voice::mp3Duration(QByteArray(512,'x')),"Non-MP3 accepted");
    check(cath_voice::validMedia(frame.repeated(2),"mp3"),"MP3 envelope unsupported");
    check(!cath_voice::validMedia(QByteArray(512001,'x'),"mp3"),"Size limit bypassed");
    QByteArray recording(256001,'x');recording.replace(0,4,"OggS");
    check(!cath_voice::validMedia(recording,"ogg"),"Microphone limit bypassed");
    check(cath_voice::validMedia(recording.left(256000),"ogg"),"Microphone boundary rejected");
    if(ok)qInfo()<<"MP3 frame validation, 30-second and 512000-byte MP3 and 256000-byte recording limits passed";
    return ok?0:1;
}
