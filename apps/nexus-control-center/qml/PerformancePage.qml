pragma ComponentBehavior: Bound

import QtQuick
import QtQuick.Layouts
import Nexus.UI

// Live graphs of the last minute. Every graph shows one thing, so none needs a
// legend, and pairs share their scale.
NexusPage {
    id: root

    required property SystemMonitor monitor

    readonly property bool narrow: width < 560
    // A quiet line would otherwise be drawn as wild peaks.
    readonly property real quietRate: 100000
    readonly property real networkMaximum: Format.roundedMaximum([...monitor.receivedHistory, ...monitor.sentHistory], quietRate)
    readonly property real diskMaximum: Format.roundedMaximum([...monitor.diskReadHistory, ...monitor.diskWriteHistory], quietRate)
    property bool eachCore: false

    function last(values: list<real>): real {
        return values.length > 0 ? values[values.length - 1] : 0;
    }

    title: qsTr("Performance")

    PlotTile {
        symbol: "office-chart-line-symbolic"
        label: qsTr("Processor")
        value: Format.percent(root.monitor.processor)
        values: root.monitor.processorHistory
        plotHeight: 160
        showPlot: !root.eachCore
        headerItems: SegmentedControl {
            objectName: "coreChoice"
            accessibleName: qsTr("Processor graph")
            options: [
                {
                    value: 0,
                    label: qsTr("Total")
                },
                {
                    value: 1,
                    label: qsTr("Cores")
                }
            ]
            currentValue: root.eachCore ? 1 : 0
            onSelected: value => root.eachCore = value === 1
        }

        GridLayout {
            id: cores

            Layout.fillWidth: true
            columns: Math.max(1, Math.floor((width + columnSpacing) / 140))
            columnSpacing: Theme.spaceMd
            rowSpacing: Theme.spaceMd
            uniformCellWidths: true

            Repeater {
                // Not made while hidden: a server can have hundreds.
                model: root.eachCore ? root.monitor.coreCount : 0

                ColumnLayout {
                    id: core

                    required property int index
                    readonly property list<real> values: root.monitor.coreHistories[index] ?? []

                    Layout.fillWidth: true
                    spacing: Theme.spaceXs

                    RowLayout {
                        Layout.fillWidth: true

                        NexusLabel {
                            Layout.fillWidth: true
                            role: NexusLabel.Role.Secondary
                            font.pixelSize: Theme.fontCaption
                            text: qsTr("Core %1").arg(core.index + 1)
                        }

                        NexusLabel {
                            font.pixelSize: Theme.fontCaption
                            text: Format.percent(root.last(core.values))
                        }
                    }

                    HistoryPlot {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 40
                        plain: true
                        accessibleName: qsTr("Core %1").arg(core.index + 1)
                        values: core.values
                    }
                }
            }
        }
    }

    GridLayout {
        Layout.fillWidth: true
        columns: root.narrow ? 1 : 2
        columnSpacing: Theme.spaceLg
        rowSpacing: Theme.spaceLg

        // Two of these in a row have the same width, one alone takes all of it.
        PlotTile {
            Layout.preferredWidth: 1
            Layout.columnSpan: root.narrow || root.monitor.swapTotal > 0 ? 1 : 2
            symbol: "dialog-memory-symbolic"
            label: qsTr("Memory")
            value: Format.percent(root.last(root.monitor.memoryHistory))
            detail: qsTr("%1 of %2").arg(Format.memory(root.monitor.memoryUsed)).arg(Format.memory(root.monitor.memoryTotal))
            values: root.monitor.memoryHistory
        }

        PlotTile {
            Layout.preferredWidth: 1
            visible: root.monitor.swapTotal > 0
            symbol: "document-swap-symbolic"
            label: qsTr("Swap")
            value: Format.percent(root.last(root.monitor.swapHistory))
            detail: qsTr("%1 of %2").arg(Format.memory(root.monitor.swapUsed)).arg(Format.memory(root.monitor.swapTotal))
            values: root.monitor.swapHistory
        }

        PlotTile {
            Layout.preferredWidth: 1
            symbol: "arrow-down-symbolic"
            label: qsTr("Download")
            value: Format.rate(root.last(values))
            values: root.monitor.receivedHistory
            maximum: root.networkMaximum
            unit: Format.Unit.Rate
        }

        PlotTile {
            Layout.preferredWidth: 1
            symbol: "arrow-up-symbolic"
            label: qsTr("Upload")
            value: Format.rate(root.last(values))
            values: root.monitor.sentHistory
            maximum: root.networkMaximum
            unit: Format.Unit.Rate
        }

        PlotTile {
            Layout.preferredWidth: 1
            symbol: "drive-harddisk-symbolic"
            label: qsTr("Disk read")
            value: Format.rate(root.last(values))
            values: root.monitor.diskReadHistory
            maximum: root.diskMaximum
            unit: Format.Unit.Rate
        }

        PlotTile {
            Layout.preferredWidth: 1
            symbol: "drive-harddisk-symbolic"
            label: qsTr("Disk write")
            value: Format.rate(root.last(values))
            values: root.monitor.diskWriteHistory
            maximum: root.diskMaximum
            unit: Format.Unit.Rate
        }
    }

    NexusCard {
        Layout.fillWidth: true
        objectName: "temperatureCard"

        CardHeader {
            symbol: "temperature-normal-symbolic"
            text: qsTr("Temperatures")
        }

        NexusLabel {
            Layout.fillWidth: true
            visible: root.monitor.temperatures.length === 0
            role: NexusLabel.Role.Secondary
            text: qsTr("This computer has no temperature sensor that can be read.")
        }

        Repeater {
            model: root.monitor.temperatures.length

            RowLayout {
                id: sensor

                required property int index
                readonly property var reading: root.monitor.temperatures[index] ?? {}
                readonly property bool hot: reading.critical > 0 && reading.celsius >= reading.critical

                Layout.fillWidth: true
                spacing: Theme.spaceMd

                NexusLabel {
                    Layout.preferredWidth: 112
                    elide: Text.ElideRight
                    wrapMode: Text.NoWrap
                    text: sensor.reading.label ?? ""
                }

                HistoryPlot {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 32
                    plain: true
                    accessibleName: sensor.reading.label ?? ""
                    values: sensor.reading.history ?? []
                    maximum: 110
                    unit: Format.Unit.Celsius
                }

                NexusSymbol {
                    // Keeps its place, so all graphs have the same width.
                    opacity: sensor.hot ? 1 : 0
                    name: "dialog-warning-symbolic"
                    color: Theme.colors.danger
                }

                NexusLabel {
                    Layout.preferredWidth: 56
                    horizontalAlignment: Text.AlignRight
                    text: Format.celsius(sensor.reading.celsius ?? 0)
                }
            }
        }
    }
}
