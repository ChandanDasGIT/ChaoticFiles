#include "androidmedia.h"

#include "webdav/remotefile.h"

#include <QJniEnvironment>
#include <QJniObject>

namespace {

constexpr char kReader[] = "io/github/chandandasgit/chaoticfiles/MediaReader";

QImage toImage(const QJniObject& bitmap)
{
    if (!bitmap.isValid()) return {};
    QImage image(bitmap.callMethod<jint>("getWidth"), bitmap.callMethod<jint>("getHeight"), QImage::Format_RGBA8888_Premultiplied);
    if (image.isNull() || image.sizeInBytes() != bitmap.callMethod<jint>("getByteCount")) return {};
    QJniEnvironment env;
    const QJniObject buffer = QJniObject::fromLocalRef(env->NewDirectByteBuffer(image.bits(), image.sizeInBytes()));
    QJniObject::callStaticMethod<void>(kReader, "copy", "(Landroid/graphics/Bitmap;Ljava/nio/ByteBuffer;)V", bitmap.object(), buffer.object());
    bitmap.callMethod<void>("recycle");
    return image;
}

jstring text(const QJniObject& string) { return string.object<jstring>(); }

jint readPart(JNIEnv* env, jclass, jlong file, jlong position, jbyteArray buffer, jint offset, jint size)
{
    std::string data(static_cast<std::size_t>(size), '\0');
    const auto got = reinterpret_cast<RemoteFile*>(file)->read(static_cast<std::uint64_t>(position), data.data(), data.size());
    if (got > 0) env->SetByteArrayRegion(buffer, offset, static_cast<jsize>(got), reinterpret_cast<const jbyte*>(data.data()));
    return static_cast<jint>(got);
}

} // namespace

namespace AndroidMedia {

PdfFile pdf(const QString& path)
{
    const QJniObject name = QJniObject::fromString(path);
    const QJniObject sizes = QJniObject::callStaticObjectMethod(kReader, "pdfSizes", "(Ljava/lang/String;)[D", text(name));
    if (!sizes.isValid()) return PdfPages::unreadable();
    QJniEnvironment env;
    const auto array = sizes.object<jdoubleArray>();
    std::vector<double> numbers(static_cast<std::size_t>(env->GetArrayLength(array)));
    if (numbers.empty()) return PdfPages::locked();
    env->GetDoubleArrayRegion(array, 0, static_cast<jsize>(numbers.size()), numbers.data());
    PdfFile file;
    for (std::size_t i = 0; i + 1 < numbers.size(); i += 2) file.pages.push_back({numbers[i], numbers[i + 1]});
    return file;
}

QImage pdfPage(const QString& path, int page, const QSize& size)
{
    const QJniObject name = QJniObject::fromString(path);
    return toImage(QJniObject::callStaticObjectMethod(kReader, "pdfPage", "(Ljava/lang/String;III)Landroid/graphics/Bitmap;",
                                                      text(name), jint(page), jint(size.width()), jint(size.height())));
}

QImage pdfPart(const QString& path, int page, const QSize& size, const QRect& part)
{
    const QJniObject name = QJniObject::fromString(path);
    return toImage(QJniObject::callStaticObjectMethod(kReader, "pdfPart", "(Ljava/lang/String;IIIIIII)Landroid/graphics/Bitmap;", text(name), jint(page),
                                                      jint(size.width()), jint(size.height()), jint(part.x()), jint(part.y()),
                                                      jint(part.width()), jint(part.height())));
}

QImage videoFrame(const QString& path, int size, std::function<bool()> cancelled)
{
    if (const auto file = RemoteFile::open(path.toStdString(), std::move(cancelled))) {
        static const bool ready = QJniEnvironment().registerNativeMethods(kReader, {{"readPart", "(JJ[BII)I", reinterpret_cast<void*>(readPart)}});
        if (!ready) return {};
        return toImage(QJniObject::callStaticObjectMethod(kReader, "remoteVideoFrame", "(JJI)Landroid/graphics/Bitmap;",
                                                          reinterpret_cast<jlong>(file.get()), static_cast<jlong>(file->size()), jint(size)));
    }
    const QJniObject name = QJniObject::fromString(path);
    return toImage(QJniObject::callStaticObjectMethod(kReader, "videoFrame", "(Ljava/lang/String;I)Landroid/graphics/Bitmap;", text(name), jint(size)));
}

QImage cover(const QString& path)
{
    const QJniObject name = QJniObject::fromString(path);
    const QJniObject bytes = QJniObject::callStaticObjectMethod(kReader, "cover", "(Ljava/lang/String;)[B", text(name));
    if (!bytes.isValid()) return {};
    QJniEnvironment env;
    const auto array = bytes.object<jbyteArray>();
    QByteArray data(env->GetArrayLength(array), Qt::Uninitialized);
    env->GetByteArrayRegion(array, 0, static_cast<jsize>(data.size()), reinterpret_cast<jbyte*>(data.data()));
    return QImage::fromData(data);
}

} // namespace AndroidMedia
