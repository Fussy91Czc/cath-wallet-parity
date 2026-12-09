#include "addressqr.h"
#include "QrCode.hpp"
#include "ReadBarcode.h"
#include <QFileInfo>
#include <QImageReader>
#include <QRegularExpression>
#include <exception>

namespace cath_qr {
bool addressShape(const QString &address) {
    static const QRegularExpression base58(QStringLiteral(R"(\A[1-9A-HJ-NP-Za-km-z]{95}(?:[1-9A-HJ-NP-Za-km-z]{11})?\z)"));
    return base58.match(address).hasMatch();
}
QImage encode(const QString &address) {
    if (!addressShape(address)) return {};
    try {
        const auto qr=qrcodegen::QrCode::encodeText(address.toUtf8().constData(),qrcodegen::QrCode::Ecc::MEDIUM);
        constexpr int border=4,scale=8;
        const int n=qr.getSize();
        QImage image((n+border*2)*scale,(n+border*2)*scale,QImage::Format_RGB32);
        image.fill(Qt::white);
        for (int y=0;y<n;++y) for (int x=0;x<n;++x) if (qr.getModule(x,y))
            for (int dy=0;dy<scale;++dy) {
                auto *line=reinterpret_cast<QRgb *>(image.scanLine((y+border)*scale+dy));
                for (int dx=0;dx<scale;++dx) line[(x+border)*scale+dx]=qRgb(0,0,0);
            }
        return image;
    } catch (const std::exception &) {return {};}
}
QString decode(const QImage &source) {
    if (source.isNull() || source.width()>4096 || source.height()>4096) return {};
    try {
        const auto image=source.convertToFormat(QImage::Format_Grayscale8);
        const ZXing::ImageView view(image.constBits(),image.width(),image.height(),ZXing::ImageFormat::Lum,image.bytesPerLine());
        ZXing::ReaderOptions options;
        options.setFormats(ZXing::BarcodeFormat::QRCode).setTryHarder(true).setTryRotate(true).setMaxNumberOfSymbols(2);
        const auto codes=ZXing::ReadBarcodes(view,options);
        if (codes.size()!=1 || !codes.front().isValid()) return {};
        auto text=QString::fromStdString(codes.front().text()).trimmed();
        if (text.startsWith(QStringLiteral("cath:"),Qt::CaseInsensitive)) text=text.mid(5);
        // Never set an amount, launch a URL, or choose another network from a QR.
        // The native wallet still performs cryptographic validation before payment.
        return addressShape(text)?text:QString();
    } catch (const std::exception &) {return {};}
}
QString decodeFile(const QUrl &file) {
    if (!file.isLocalFile()) return {};
    const QFileInfo info(file.toLocalFile());
    if (!info.isFile() || info.size()<=0 || info.size()>20*1024*1024) return {};
    QImageReader reader(info.absoluteFilePath());
    const auto size=reader.size();
    if (!size.isValid() || size.width()>4096 || size.height()>4096) return {};
    return decode(reader.read());
}
}
