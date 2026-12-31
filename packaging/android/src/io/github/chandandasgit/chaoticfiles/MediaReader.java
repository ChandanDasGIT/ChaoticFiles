package io.github.chandandasgit.chaoticfiles;

import android.graphics.Bitmap;
import android.graphics.Color;
import android.graphics.Matrix;
import android.graphics.pdf.PdfRenderer;
import android.media.MediaDataSource;
import android.media.MediaMetadataRetriever;
import android.os.ParcelFileDescriptor;
import java.io.File;
import java.io.IOException;
import java.nio.ByteBuffer;

/** What Android reads itself: PDF pages, a picture from a video, and the cover of a song. */
final class MediaReader {
    private MediaReader() {}

    private static PdfRenderer openPdf(String path) throws IOException {
        return new PdfRenderer(ParcelFileDescriptor.open(new File(path), ParcelFileDescriptor.MODE_READ_ONLY));
    }

    /** Width and height of each page in points; empty if it needs a password, null if it cannot be read. */
    static synchronized double[] pdfSizes(String path) {
        try (PdfRenderer pdf = openPdf(path)) {
            final double[] sizes = new double[2 * pdf.getPageCount()];
            for (int i = 0; i < pdf.getPageCount(); ++i) {
                try (PdfRenderer.Page page = pdf.openPage(i)) {
                    sizes[2 * i] = page.getWidth();
                    sizes[2 * i + 1] = page.getHeight();
                }
            }
            return sizes;
        } catch (SecurityException locked) {
            return new double[0];
        } catch (IOException | RuntimeException broken) {
            return null;
        }
    }

    static synchronized Bitmap pdfPage(String path, int number, int width, int height) {
        try (PdfRenderer pdf = openPdf(path); PdfRenderer.Page page = pdf.openPage(number - 1)) {
            final Bitmap picture = Bitmap.createBitmap(width, height, Bitmap.Config.ARGB_8888);
            picture.eraseColor(Color.WHITE);
            page.render(picture, null, null, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY);
            return picture;
        } catch (IOException | RuntimeException | OutOfMemoryError broken) {
            return null;
        }
    }

    static synchronized Bitmap pdfPart(String path, int number, int width, int height, int x, int y, int partWidth, int partHeight) {
        try (PdfRenderer pdf = openPdf(path); PdfRenderer.Page page = pdf.openPage(number - 1)) {
            final Bitmap picture = Bitmap.createBitmap(partWidth, partHeight, Bitmap.Config.ARGB_8888);
            picture.eraseColor(Color.WHITE);
            final Matrix place = new Matrix();
            place.setScale((float) width / page.getWidth(), (float) height / page.getHeight());
            place.postTranslate(-x, -y);
            page.render(picture, null, place, PdfRenderer.Page.RENDER_MODE_FOR_DISPLAY);
            return picture;
        } catch (IOException | RuntimeException | OutOfMemoryError broken) {
            return null;
        }
    }

    static Bitmap videoFrame(String path, int size) {
        final MediaMetadataRetriever video = new MediaMetadataRetriever();
        try {
            video.setDataSource(path);
            return frame(video, size);
        } catch (RuntimeException broken) {
            return null;
        } finally {
            try { video.release(); } catch (IOException ignored) { }
        }
    }

    static native int readPart(long file, long position, byte[] buffer, int offset, int size);

    /** From a file the app reads itself, a part at a time. */
    static Bitmap remoteVideoFrame(long file, long length, int size) {
        final MediaMetadataRetriever video = new MediaMetadataRetriever();
        try {
            video.setDataSource(new MediaDataSource() {
                private boolean closed;
                @Override public synchronized int readAt(long position, byte[] buffer, int offset, int count) {
                    return closed ? -1 : count == 0 ? 0 : readPart(file, position, buffer, offset, count);
                }
                @Override public long getSize() { return length; }
                @Override public synchronized void close() { closed = true; }
            });
            return frame(video, size);
        } catch (RuntimeException broken) {
            return null;
        } finally {
            try { video.release(); } catch (IOException ignored) { }
        }
    }

    private static Bitmap frame(MediaMetadataRetriever video, int size) {
        final Bitmap frame = video.getScaledFrameAtTime(3000000, MediaMetadataRetriever.OPTION_CLOSEST_SYNC, size, size);
        return frame == null || frame.getConfig() == Bitmap.Config.ARGB_8888 ? frame : frame.copy(Bitmap.Config.ARGB_8888, false);
    }

    static byte[] cover(String path) {
        final MediaMetadataRetriever song = new MediaMetadataRetriever();
        try {
            song.setDataSource(path);
            return song.getEmbeddedPicture();
        } catch (RuntimeException broken) {
            return null;
        } finally {
            try { song.release(); } catch (IOException ignored) { }
        }
    }

    static void copy(Bitmap picture, ByteBuffer out) { picture.copyPixelsToBuffer(out); }
}
