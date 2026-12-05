import QtQuick
import QtQuick.Controls

Item {
    id: root
    // Studio slot inspector: inspects contentSlot definitions on the active page,
    // shows which component occupies each slot, offers Default/Override selection,
    // shared appearance controls, binding selection and state preview.
    // Skins select layout, appearance and configured input roles through properties.
    required property var session
    required property var page
    required property var options
    required property var appearance
    property var selectedIds:[]
    property string pageId:""
    signal closed()
    signal operation(string name)

    readonly property real unit:((appearance || {}).typographyScale || 1)*Math.min(width/1280,height/720)
    readonly property var pageItems:(page && page.items || [])
    // Components that define slots (carry a contentSlot definition).
    readonly property var slots:pageItems.filter(item=>item.contentSlot && item.contentSlot.id)
    // A child links to the slot owner's component ID, which may differ from the public slot name.
    function occupantFor(ownerId){
        return pageItems.find(item=>item.parentId===ownerId) || null
    }
    // Permitted component kinds for a slot.
    function permittedFor(slotId){
        const slot=slots.find(s=>s.contentSlot.id===slotId)
        return slot?slot.contentSlot.permitted || []:[]
    }
    // Components eligible to occupy a slot (matching permitted kinds, or all if empty).
    function eligibleFor(slotId){
        const permitted=permittedFor(slotId)
        const currentSlot=slots.find(s=>s.contentSlot.id===slotId)
        if(!currentSlot)return []
        return pageItems.filter(item=>{
            if(item.id===currentSlot.id)return false
            if(item.parentId && item.parentId!==currentSlot.id)return false
            if(permitted.length===0)return true
            return permitted.indexOf(item.componentType)>=0
        })
    }
    property int selectedSlot:0
    property int selected:0
    readonly property bool overrideMode: !!currentOccupant
    property string message:""

    readonly property var currentSlot:slots[selectedSlot] || null
    readonly property var slotDefinition: currentSlot ? currentSlot.contentSlot : ({})
    readonly property var currentOccupant:currentSlot?occupantFor(currentSlot.id):null
    readonly property var eligible:currentSlot?eligibleFor(currentSlot.contentSlot.id):[]
    readonly property var slotLabels:slots.map(s=>s.contentSlot.label || s.contentSlot.id)
    readonly property var occupantLabels:eligible.map(i=>i.name || i.componentType || "Untitled")

    // Return to the owning inspector when the outer shell closes this overlay.
    function close(){closed()}
    // Follow the same return behavior for Back sent by the outer shell.
    function back(){closed()}
    // Select a slot from the draft so the mode always reflects its actual occupant.
    function chooseSlot(index){selectedSlot=index;message=""}
    // Reuse Studio's placement review to remove the override without deleting its component.
    function restoreDefault(){
        if(!currentOccupant){message=qsTr("This slot is already using its default.");return}
        operation("slot-default:"+currentOccupant.id)
    }
    // Change the draft occupant through the same validated placement transaction as the canvas.
    function pickOccupant(index){
        if(index<0 || index>=eligible.length)return
        const item=eligible[index]
        const slot=currentSlot
        if(!slot)return
        if(item.parentId===slot.id){message=qsTr("Already occupying this slot.");return}
        if(currentOccupant){message=qsTr("Move the current occupant out before assigning a different component.");return}
        const placement=Object.assign({},item.placement,{x:0,y:0})
        const success=run("place",{placements:[{id:item.id,parentId:slot.id,categoryId:slot.categoryId || "",placement:placement}]})
        if(success){message=qsTr("Slot overridden · Apply publishes");view="slots";selected=selectedSlot}
    }
    // Keep the dialog open and show the session's refusal when placement cannot be applied.
    function run(op,args){
        const success=session.execute(op,args,pageId)
        if(!success){message=session.errorString;return false}
        message="Draft updated · nothing applied.";return true
    }
    // Preserve the same label order for rendering, pointer selection and the remote.
    function labels(){
        if(view==="occupants")return occupantLabels.concat([qsTr("Back")])
        if(slotLabels.length===0)return ["No slots defined on this page.","Back"]
        if(view==="preview")return [qsTr("Active content"),qsTr("Default content"),qsTr("Back")]
        return slotLabels.map((l,i)=>(i===selectedSlot?"▸ ":"")+l+(overrideMode && i===selectedSlot?" · Override":"")).concat([qsTr("Restore default…"),qsTr("Choose occupant…"),qsTr("Appearance"),qsTr("Bindings"),qsTr("Preview"),qsTr("Back")])
    }
    // Dispatch only the currently highlighted choice in the active subview.
    function activate(){
        const lbl=labels()
        if(view==="occupants"){occupantCommand(inputManager.confirm);return}
        if(view==="preview"){previewCommand(inputManager.confirm);return}
        if(selected===lbl.length-1){closed();return}
        if(slots.length && selected<slots.length){chooseSlot(selected);return}
        if(selected===slots.length){restoreDefault();return}
        if(selected===slots.length+1){view="occupants";selected=0;return}
        if(selected===slots.length+2){operation("slot-appearance:"+(currentOccupant || currentSlot).id);return}
        if(selected===slots.length+3){operation("slot-bindings:"+(currentOccupant || currentSlot).id);return}
        if(selected===slots.length+4){view="preview";selected=0;return}
    }
    property string view:"slots"
    // Trap directional input inside the inspector until Back restores the opener.
    function handleCommand(command){
        if(view==="occupants"){occupantCommand(command);return}
        if(view==="preview"){previewCommand(command);return}
        if(command===inputManager.back){closed();return}
        if(command===inputManager.confirm){activate();return}
        if(command===inputManager.navigateDown || command===inputManager.navigateRight)selected=Math.min(labels().length-1,selected+1)
        else if(command===inputManager.navigateUp || command===inputManager.navigateLeft)selected=Math.max(0,selected-1)
    }
    // Select a replacement with Confirm or leave the draft untouched with Back.
    function occupantCommand(command){
        if(command===inputManager.back){view="slots";selected=0;return}
        if(command===inputManager.confirm){
            if(selected===eligible.length){view="slots";selected=selectedSlot;return}
            pickOccupant(selected);return
        }
        if(command===inputManager.navigateDown || command===inputManager.navigateRight)selected=Math.min(eligible.length,selected+1)
        else if(command===inputManager.navigateUp || command===inputManager.navigateLeft)selected=Math.max(0,selected-1)
    }
    // Review the content choice without changing draft placement or invoking its action.
    function previewCommand(command){
        if(command===inputManager.back || command===inputManager.confirm && selected===2){view="slots";selected=selectedSlot;message="";return}
        if(command===inputManager.navigateDown || command===inputManager.navigateRight)selected=Math.min(2,selected+1)
        else if(command===inputManager.navigateUp || command===inputManager.navigateLeft)selected=Math.max(0,selected-1)
        const sample=selected===0 && currentOccupant ? currentOccupant : currentSlot
        message=sample ? qsTr("Preview · %1").arg(sample.name || sample.componentType) : ""
    }
    Rectangle {
        anchors.centerIn:parent;width:Math.min(parent.width-48*root.unit,760*root.unit);height:Math.min(parent.height-48*root.unit,640*root.unit);radius:18;color:root.appearance.surfaceColor;border.width:2;border.color:root.appearance.focusColor
        Column {anchors.fill:parent;anchors.margins:22*root.unit;spacing:12*root.unit
            Text {id:title;textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";width:parent.width;text:qsTr("Slot Inspector");color:root.appearance.textColor;font.pixelSize:26*root.unit;elide:Text.ElideRight}
            Text {id:instructions;textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";width:parent.width;text:slots.length?qsTr("Select a slot to inspect its occupants and permitted components."):qsTr("This page has no content slots.");color:root.appearance.mutedColor;font.pixelSize:17*root.unit;wrapMode:Text.Wrap}
            ListView {id:list;width:parent.width;height:Math.max(52*root.unit,parent.height-title.height-instructions.height-(currentSlot?slotDetails.height+1:0)-(notice.visible?notice.height:0)-5*parent.spacing);clip:true;model:root.labels();currentIndex:root.selected;spacing:6;highlightRangeMode:ListView.ApplyRange;highlightMoveDuration:0
                delegate:Rectangle {required property int index;required property string modelData;width:list.width;height:52*root.unit;radius:8;color:index===root.selected?root.appearance.selectedColor:"transparent";border.width:index===root.selected?2:0;border.color:root.appearance.focusColor
                    Accessible.role: Accessible.Button
                    Accessible.name: modelData
                    Accessible.focused: index===root.selected
                    Accessible.onPressAction: {root.selected=index;root.activate()}
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";anchors.fill:parent;anchors.margins:12;text:modelData;color:root.appearance.textColor;font.pixelSize:19*root.unit;elide:Text.ElideRight}
                    MouseArea {anchors.fill:parent;onClicked:{root.selected=index;root.activate()}}
                }
            }
            Rectangle {visible:!!currentSlot;width:parent.width;height:1;color:root.appearance.mutedColor}
            Column {id:slotDetails;visible:!!currentSlot;spacing:10*root.unit;width:parent.width
                Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:slotDefinition.label || "Slot";color:root.appearance.textColor;font.pixelSize:22*root.unit;font.bold:true}
                Row {spacing:12*root.unit
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:"Kind:";color:root.appearance.mutedColor;font.pixelSize:17*root.unit}
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:slotDefinition.kind || "";color:root.appearance.textColor;font.pixelSize:17*root.unit}
                }
                Row {spacing:12*root.unit
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:"Permitted:";color:root.appearance.mutedColor;font.pixelSize:17*root.unit}
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:(slotDefinition.permitted || []).join(", ") || qsTr("Any");color:root.appearance.textColor;font.pixelSize:17*root.unit;wrapMode:Text.Wrap}
                }
                Row {spacing:12*root.unit
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:"Occupant:";color:root.appearance.mutedColor;font.pixelSize:17*root.unit}
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:currentOccupant?(currentOccupant.name || currentOccupant.componentType):"None";color:root.appearance.textColor;font.pixelSize:17*root.unit;elide:Text.ElideRight}
                }
                Row {spacing:12*root.unit
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:"Mode:";color:root.appearance.mutedColor;font.pixelSize:17*root.unit}
                    Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";text:overrideMode?"Override":"Default";color:overrideMode?root.appearance.focusColor:root.appearance.textColor;font.pixelSize:17*root.unit}
                }
            }
            Text {id:notice;visible:text.length>0;textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";width:parent.width;text:root.message;color:root.appearance.mutedColor;font.pixelSize:15*root.unit;wrapMode:Text.Wrap;maximumLineCount:2;elide:Text.ElideRight}
        }
    }
}
