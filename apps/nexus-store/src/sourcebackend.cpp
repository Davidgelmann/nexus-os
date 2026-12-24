#include "sourcebackend.h"

#include "markup.h"

#include <QCoreApplication>
#include <QLocale>

namespace
{

struct Text {
    Q_DECLARE_TR_FUNCTIONS(Store)
};

QString whatFailed(const Operation &operation)
{
    switch (operation.kind) {
    case Operation::Kind::Install:
        return Text::tr("%1 could not be installed.").arg(operation.entry.name);
    case Operation::Kind::Remove:
        return Text::tr("%1 could not be removed.").arg(operation.entry.name);
    case Operation::Kind::Refresh:
        return Text::tr("The catalogue could not be refreshed.");
    case Operation::Kind::AddFlathub:
        return Text::tr("Flathub could not be added.");
    }
    return {};
}

QString why(const Outcome &outcome)
{
    const QString packages = QLocale().createSeparatedList(outcome.packages);
    switch (outcome.error) {
    case Outcome::Error::None:
    case Outcome::Error::Cancelled:
        return {};
    case Outcome::Error::NotAuthorized:
        return Text::tr("Permission was not given. Try again and enter your password when asked.");
    case Outcome::Error::NoNetwork:
        return Text::tr("The download did not work. Check the internet connection and try again.");
    case Outcome::Error::NoSpace:
        return Text::tr("There is not enough free space. Delete files you do not need and try again.");
    case Outcome::Error::Busy:
        return Text::tr("Another program is changing the installed software. Try again when it is done.");
    case Outcome::Error::NotFound:
        return Text::tr("The source no longer has it. Refresh the catalogue and try again.");
    case Outcome::Error::NotAvailable:
        return Text::tr("The software service is not available. Restart the computer if this does not change.");
    case Outcome::Error::Essential:
        return Text::tr("The system needs these packages, which would be removed: %1.").arg(packages);
    case Outcome::Error::WouldRemove:
        return Text::tr("It would remove other packages: %1. Nothing was changed.").arg(packages);
    case Outcome::Error::Failed:
        return outcome.details.isEmpty()
                   ? Text::tr("The software service gave no reason. Try again later.")
                   : Text::tr("Message of the service: %1").arg(markup::line(outcome.details, 500));
    }
    return {};
}

} // namespace

QString describe(const Outcome &outcome, const Operation &operation)
{
    if (outcome.error == Outcome::Error::None || outcome.error == Outcome::Error::Cancelled) {
        return {};
    }
    return whatFailed(operation) + u' ' + why(outcome);
}
