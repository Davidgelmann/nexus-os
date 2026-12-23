import QtQuick

Text {
    id: root

    enum Role {
        Body,
        Secondary,
        Heading,
        Title,
        Display
    }

    property int role: NexusLabel.Role.Body

    color: role === NexusLabel.Role.Secondary ? Theme.colors.textSecondary : Theme.colors.textPrimary
    font.family: Theme.fontFamily
    font.weight: role === NexusLabel.Role.Heading || role === NexusLabel.Role.Title ? Font.DemiBold : role === NexusLabel.Role.Display ? Font.Light : Font.Normal
    font.pixelSize: {
        switch (role) {
        case NexusLabel.Role.Heading:
            return Theme.fontHeading;
        case NexusLabel.Role.Title:
            return Theme.fontTitle;
        case NexusLabel.Role.Display:
            return Theme.fontDisplay;
        default:
            return Theme.fontBody;
        }
    }
    textFormat: Text.PlainText
    wrapMode: Text.WrapAtWordBoundaryOrAnywhere

    Accessible.role: role === NexusLabel.Role.Heading || role === NexusLabel.Role.Title ? Accessible.Heading : Accessible.StaticText
    Accessible.name: text
}
