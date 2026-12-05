import QtQuick

Item {
    id: root
    // Reusable status indicator template for skins. Renders loading, error or
    // empty states with configurable icon, message, retry action and appearance.
    // Skins select this template for status surfaces and configure layout,
    // appearance and input roles through its properties.
    property string statusKind: "none"
    property string message:""
    property string icon:""
    property color ink:"#AAB5C9"
    property color surface:"transparent"
    property var appearance:({})
    property real unit:1
    property real maximumTextWidth: 400 * unit
    property bool retryable:false
    property var retryAction:({})
    property bool accessible:true

    readonly property bool show: statusKind !== "none"
    readonly property bool showError: statusKind === "error"

    visible: show
    Accessible.role: Accessible.StaticText
    Accessible.ignored: !accessible || !show
    Accessible.name:accessible&&show?message:""
    Accessible.description:accessible&&show?unavailableReason:""

    property string unavailableReason:""

    Column {
        anchors.centerIn: parent
        width: Math.max(0, Math.min(root.width - 32, root.maximumTextWidth))
        spacing: 10 * unit
        Image {
            visible:!!icon;source:icon;width:32*unit;height:width;fillMode:Image.PreserveAspectFit
            smooth:true
        }
        Text {
            visible:!!message;text:message;textFormat:Text.PlainText;color:ink;font.pixelSize:18*unit
            font.family:root.appearance.fontFamily || "DejaVu Sans"
            wrapMode:Text.Wrap
            horizontalAlignment:Text.AlignHCenter;width:parent.width
        }
        Rectangle {
            visible:retryable && showError;width:120*unit;height:36*unit;radius:height/2
            color:root.ink;border.color:"transparent"
            Text {anchors.centerIn:parent;text:qsTr("Retry");color:root.surface;font.bold:true;font.pixelSize:14*unit}
            MouseArea {anchors.fill:parent;enabled:!!retryAction.type;onClicked:if(retryAction.type)root.retryClicked(retryAction)}
        }
    }
    signal retryClicked(var action)
}
