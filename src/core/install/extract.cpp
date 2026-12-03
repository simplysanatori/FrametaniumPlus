#include "extract.h"
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <archive.h>
#include <archive_entry.h>
#include <sys/stat.h>

namespace ftp::archive {

namespace {
// A relative archive name with no "..", no absolute part; normalised ("./a//b" -> "a/b"). Empty = refuse.
QString safeRelative(const QString& name) {
    if (name.isEmpty() || name.startsWith('/')) return {};
    QStringList out;
    for (const QString& part : name.split('/', Qt::SkipEmptyParts)) {
        if (part == ".") continue;
        if (part == "..") return {};
        out << part;
    }
    return out.join('/');
}

// A symlink at `rel` pointing to `target` must stay inside the root.
bool linkStaysInside(const QString& rel, const QString& target) {
    if (target.isEmpty() || target.startsWith('/')) return false;
    QStringList stack = rel.split('/');
    stack.removeLast();   // the link's own folder
    for (const QString& part : target.split('/', Qt::SkipEmptyParts)) {
        if (part == ".") continue;
        if (part == "..") {
            if (stack.isEmpty()) return false;
            stack.removeLast();
        } else stack << part;
    }
    return true;
}
} // namespace

bool extract(const QString& archivePath, const QString& destDirIn, QString* error, const std::function<bool()>& cancelled) {
    auto fail = [&](const QString& m) { if (error) *error = m; return false; };
    if (!QDir().mkpath(destDirIn)) return fail("cannot make " + destDirIn);
    // A real path, so the symlink check does not trip over a symlinked parent folder.
    const QString dest = QFileInfo(destDirIn).canonicalFilePath();
    if (dest.isEmpty()) return fail("cannot use " + destDirIn);

    struct archive* a = archive_read_new();
    archive_read_support_format_all(a);
    archive_read_support_filter_all(a);
    struct archive* w = archive_write_disk_new();
    archive_write_disk_set_options(w, ARCHIVE_EXTRACT_TIME | ARCHIVE_EXTRACT_PERM | ARCHIVE_EXTRACT_SECURE_SYMLINKS |
                                          ARCHIVE_EXTRACT_SECURE_NODOTDOT);
    archive_write_disk_set_standard_lookup(w);
    auto cleanup = [&] {
        archive_read_free(a);
        archive_write_free(w);
    };
    if (archive_read_open_filename(a, QFile::encodeName(archivePath).constData(), 1 << 16) != ARCHIVE_OK) {
        const QString m = QString::fromLocal8Bit(archive_error_string(a));
        cleanup();
        return fail("cannot open the download: " + m);
    }
    struct archive_entry* e = nullptr;
    int r;
    while ((r = archive_read_next_header(a, &e)) == ARCHIVE_OK || r == ARCHIVE_WARN) {
        if (cancelled && cancelled()) { cleanup(); return fail("cancelled"); }
        const QString name = QString::fromUtf8(archive_entry_pathname_utf8(e) ? archive_entry_pathname_utf8(e)
                                                                             : archive_entry_pathname(e));
        const QString rel = safeRelative(name);
        if (rel.isEmpty()) {
            if (name == "." || name == "./") continue;
            cleanup();
            return fail("unsafe path in the download: " + name);
        }
        if (rel.startsWith("__MACOSX/") || rel == "__MACOSX") { archive_read_data_skip(a); continue; }
        const mode_t type = archive_entry_filetype(e);
        const bool hard = archive_entry_hardlink(e) != nullptr;
        if (!hard && type != AE_IFREG && type != AE_IFDIR && type != AE_IFLNK) {
            cleanup();
            return fail("unsupported file type in the download: " + name);
        }
        if (type == AE_IFLNK) {
            const char* t = archive_entry_symlink(e);
            if (!linkStaysInside(rel, QString::fromUtf8(t ? t : ""))) {
                cleanup();
                return fail("link points outside the download: " + name);
            }
        }
        if (const char* hl = archive_entry_hardlink(e)) {
            const QString hrel = safeRelative(QString::fromUtf8(hl));
            if (hrel.isEmpty()) { cleanup(); return fail("unsafe hard link in the download: " + name); }
            archive_entry_copy_hardlink(e, QFile::encodeName(dest + "/" + hrel).constData());
        }
        archive_entry_copy_pathname(e, QFile::encodeName(dest + "/" + rel).constData());
        // No setuid/setgid/sticky; always readable and writable by us.
        const mode_t perm = archive_entry_perm(e) & 0777;
        archive_entry_set_perm(e, type == AE_IFDIR ? (perm | 0700) : (perm | 0600));
        if (archive_write_header(w, e) != ARCHIVE_OK) {
            const QString m = QString::fromLocal8Bit(archive_error_string(w));
            cleanup();
            return fail("cannot unpack " + name + ": " + m);
        }
        if (type == AE_IFREG && archive_entry_size(e) > 0) {
            const void* buf;
            size_t size;
            la_int64_t off;
            int rr;
            while ((rr = archive_read_data_block(a, &buf, &size, &off)) == ARCHIVE_OK) {
                if (archive_write_data_block(w, buf, size, off) != ARCHIVE_OK) {
                    const QString m = QString::fromLocal8Bit(archive_error_string(w));
                    cleanup();
                    return fail("cannot unpack " + name + ": " + m);
                }
            }
            if (rr != ARCHIVE_EOF) {
                const QString m = QString::fromLocal8Bit(archive_error_string(a));
                cleanup();
                return fail("the download is damaged: " + m);
            }
        }
        if (archive_write_finish_entry(w) != ARCHIVE_OK) {
            const QString m = QString::fromLocal8Bit(archive_error_string(w));
            cleanup();
            return fail("cannot unpack " + name + ": " + m);
        }
    }
    if (r != ARCHIVE_EOF) {
        const QString m = QString::fromLocal8Bit(archive_error_string(a));
        cleanup();
        return fail("the download is damaged: " + m);
    }
    archive_write_close(w);
    cleanup();
    // Links through other links can still point out (d/up -> .., d/x -> up/..): resolve every one.
    QDirIterator it(dest, QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QFileInfo fi(it.next());
        if (!fi.isSymLink()) continue;
        const QString real = fi.canonicalFilePath();
        const bool inside = !real.isEmpty() ? (real == dest || real.startsWith(dest + "/"))
                                            : !fi.symLinkTarget().isEmpty() && fi.symLinkTarget().startsWith(dest + "/");
        if (!inside) return fail("link points outside the download: " + fi.filePath().mid(dest.size() + 1));
    }
    return true;
}

QString contentRoot(const QString& dir) {
    const QFileInfoList top = QDir(dir).entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    // Not when that folder is a standard one (a release that is just bin/...).
    static const QStringList plain{"bin", "lib", "lib64", "share", "usr", "libexec", "etc"};
    if (top.size() == 1 && top.first().isDir() && !top.first().isSymLink() && !plain.contains(top.first().fileName()))
        return top.first().absoluteFilePath();
    return dir;
}

} // namespace ftp::archive
