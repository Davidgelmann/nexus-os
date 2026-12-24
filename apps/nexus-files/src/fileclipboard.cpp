#include "fileclipboard.h"

#include "filenames.h"

#include <KUrlMimeData>

#include <QClipboard>
#include <QGuiApplication>
#include <QMimeData>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace
{

constexpr auto KdeCut = "application/x-kde-cutselection"_L1;
constexpr auto GnomeFiles = "x-special/gnome-copied-files"_L1;

} // namespace

FileClipboard::FileClipboard(QObject *parent)
    : QObject(parent)
{
    connect(QGuiApplication::clipboard(), &QClipboard::dataChanged, this, &FileClipboard::read);
    read();
}

QMimeData *FileClipboard::makeData(const QList<QUrl> &urls, bool cut)
{
    auto *data = new QMimeData;
    KUrlMimeData::setUrls(urls, urls, data);
    data->setData(KdeCut, cut ? "1" : "0");
    if (std::all_of(urls.cbegin(), urls.cend(), [](const QUrl &url) { return url.isLocalFile(); })) {
        QByteArray gnome = cut ? "cut" : "copy";
        for (const QUrl &url : urls) {
            gnome += '\n' + url.toEncoded();
        }
        data->setData(GnomeFiles, gnome);
    }
    return data;
}

QList<QUrl> FileClipboard::readData(const QMimeData *data, bool &cut)
{
    cut = false;
    if (data == nullptr) {
        return {};
    }
    const QList<QUrl> urls = KUrlMimeData::urlsFromMimeData(data);
    // Web addresses are copied as links too. They are not files to paste.
    if (urls.isEmpty() || !std::all_of(urls.cbegin(), urls.cend(), filenames::isSupported)) {
        return {};
    }
    cut = data->hasFormat(KdeCut) ? data->data(KdeCut).startsWith('1') : data->data(GnomeFiles).startsWith("cut\n");
    return urls;
}

void FileClipboard::set(const QList<QUrl> &urls, bool cut)
{
    if (!urls.isEmpty()) {
        QGuiApplication::clipboard()->setMimeData(makeData(urls, cut));
    }
}

void FileClipboard::clearMoved(const QList<QUrl> &urls)
{
    if (m_cut && std::all_of(urls.cbegin(), urls.cend(), [this](const QUrl &url) { return m_urls.contains(url); })) {
        QGuiApplication::clipboard()->clear();
    }
}

void FileClipboard::read()
{
    bool cut = false;
    const QList<QUrl> urls = readData(QGuiApplication::clipboard()->mimeData(), cut);
    if (urls != m_urls || cut != m_cut) {
        m_urls = urls;
        m_cut = cut;
        Q_EMIT changed();
    }
}
