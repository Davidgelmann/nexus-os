#include "kioerrors.h"

#include "filenames.h"

#include <KIO/Global>
#include <KJob>

#include <QCoreApplication>

namespace
{

QString tr(const char *text)
{
    return QCoreApplication::translate("kioerrors", text);
}

} // namespace

QString kioerrors::text(const KJob &job)
{
    // KIO puts the path or address into the error text.
    const QString place = filenames::forDisplay(job.errorText());
    switch (job.error()) {
    case KIO::ERR_ACCESS_DENIED:
    case KIO::ERR_CANNOT_ENTER_DIRECTORY:
    case KIO::ERR_CANNOT_OPEN_FOR_READING:
        return tr("You do not have permission to read “%1”.").arg(place);
    case KIO::ERR_WRITE_ACCESS_DENIED:
    case KIO::ERR_CANNOT_OPEN_FOR_WRITING:
    case KIO::ERR_CANNOT_MKDIR:
        return tr("You do not have permission to change “%1”.").arg(place);
    case KIO::ERR_CANNOT_DELETE:
    case KIO::ERR_CANNOT_RMDIR:
        return tr("“%1” could not be deleted. You may not have permission, or it is in use.").arg(place);
    case KIO::ERR_DOES_NOT_EXIST:
        return tr("“%1” no longer exists.").arg(place);
    case KIO::ERR_IS_FILE:
        return tr("“%1” is a file, not a folder.").arg(place);
    case KIO::ERR_FILE_ALREADY_EXIST:
    case KIO::ERR_DIR_ALREADY_EXIST:
        return tr("“%1” already exists. Nothing was changed.").arg(place);
    case KIO::ERR_DISK_FULL:
        return tr("There is not enough free space on the disk. Free some space and try again.");
    case KIO::ERR_CANNOT_MOVE_INTO_ITSELF:
    case KIO::ERR_CYCLIC_COPY:
        return tr("A folder cannot be copied or moved into itself.");
    case KIO::ERR_TRASH_FILE_TOO_LARGE:
        return tr("This is too large for the trash. Use Shift+Delete to delete it permanently.");
    case KIO::ERR_TRASH_NOT_AVAILABLE:
        return tr("This drive has no trash. Use Shift+Delete to delete items permanently.");
    default:
        return job.errorString();
    }
}
