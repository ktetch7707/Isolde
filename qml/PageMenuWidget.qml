import QtQuick

Item {
    id:root
    property var pages:[]
    property var sections:[]
    signal sectionRequested(string id)
    signal backRequested()
    readonly property var destinations:pages.slice().concat([{id:":back",name:qsTr("Back")}],
        sections.map(section=>({id:":section:"+section.id,name:section.name || section.id})))
    // Track live page names and skip deleted destinations without rewriting the saved menu.
    readonly property var entries:style.pageMenuPages===undefined?pages:
        style.pageMenuPages.map(id=>destinations.find(page=>page.id===id)).filter(Boolean)
    property string activeId:""
    property var style:({})
    property var appearance:({})
    property real unit:1
    property bool readOnly:false
    property bool trialNavigation:false
    property bool engaged:false
    property bool highlighted:false
    property int selected:Math.max(0,entries.findIndex(p=>p.id===activeId))
    property var selectedPageId:undefined
    readonly property var layout:style.layout || ({})
    readonly property bool horizontal:layout.mode==="row"
    readonly property bool centered:horizontal && style.pageMenuEntryStyle==="carousel"
    readonly property int capacity:horizontal?layout.visibleColumns || layout.columns || 6:layout.rows || 6
    readonly property real padding:(layout.padding || 0)*unit
    readonly property bool validGeometry:width>2*padding+(horizontal?(capacity-1)*(layout.gap || 0)*unit:0) && height>2*padding+(horizontal?0:(capacity-1)*(layout.gap || 0)*unit)
    signal engage()
    signal launch(var action)
    onEntriesChanged:{
        const retained=entries.findIndex(page=>page.id===selectedPageId)
        const active=entries.findIndex(page=>page.id===activeId)
        selectEntry(retained>=0?retained:active>=0?active:Math.max(0,Math.min(selected,entries.length-1)))
    }
    onActiveIdChanged:{const active=entries.findIndex(p=>p.id===activeId);if(active>=0)selectEntry(active)}
    // Keep the same selected destination when the page changes focus or appearance.
    function selectEntry(index){
        selected=index
        selectedPageId=entries[index]?.id
    }
    function activate(index){
        if(readOnly || !validGeometry || !entries[index])return
        selectEntry(index)
        const page=entries[index]
        if(page.id===":back"){backRequested();return}
        if(page.id && page.id.startsWith(":section:")){sectionRequested(page.id.slice(9));return}
        launch(page.id?{type:"open-page",pageId:page.id}:{type:"root-page"})
    }
    function handleCommand(command){
        if((readOnly && !trialNavigation) || !validGeometry || !entries.length)return false
        if(command===inputManager.back)return false
        if(command===inputManager.confirm){activate(selected);return true}
        const previous=horizontal?inputManager.navigateLeft:inputManager.navigateUp
        const next=horizontal?inputManager.navigateRight:inputManager.navigateDown
        if(command!==previous && command!==next)return false
        let index=selected+(command===previous?-1:1)
        if(layout.wrap===true && entries.length>1)index=(index+entries.length)%entries.length
        if(index<0 || index>=entries.length)return false
        selectEntry(index);return true
    }
    Rectangle {anchors.fill:parent;radius:(root.style.radius || 0)*root.unit
        readonly property color ink:root.style.surfaceColor || root.appearance.surfaceColor || "transparent"
        color:Qt.rgba(ink.r,ink.g,ink.b,root.style.surfaceOpacity===undefined?1:root.style.surfaceOpacity)
    }
    ListView {
        id:list;objectName:"pageMenuList"
        visible:root.validGeometry
        anchors.fill:parent;anchors.margins:root.padding;clip:true
        orientation:root.horizontal?ListView.Horizontal:ListView.Vertical
        spacing:(root.layout.gap || 0)*root.unit;model:root.validGeometry?root.entries:[]
        currentIndex:root.selected
        highlightRangeMode:root.centered?ListView.StrictlyEnforceRange:ListView.ApplyRange
        preferredHighlightBegin:root.centered?width/3:0
        preferredHighlightEnd:root.centered?2*width/3:width
        onCurrentIndexChanged: if (!root.centered) positionViewAtIndex(currentIndex,ListView.Contain)
        delegate:HomeCard {
            required property var modelData
            required property int index
            objectName:"pageMenuEntry-"+index
            width:root.horizontal?(list.width-(root.capacity-1)*list.spacing)/root.capacity:list.width
            height:root.horizontal?list.height:(list.height-(root.capacity-1)*list.spacing)/root.capacity
            scale:root.centered && root.selected!==index ? 0.78 : 1
            // Short tabs have room for one centered label. Keep current-page
            // emphasis separate from the moving remote focus outline.
            readonly property bool tabEntry:root.style.pageMenuEntryStyle==="tabs"
            item:({name:modelData.name,current:modelData.id===root.activeId,appSymbol:modelData.name.slice(0,1),
                presentation:Object.assign({},tabEntry?{bodyAlign:"center",bodyPadding:0,bodyLines:1,bodyWrap:false,bodyBold:modelData.id===root.activeId}: {},root.style,{variant:tabEntry?"text":root.centered?"summary":root.style.pageMenuEntryStyle || "text",layout:undefined})})
            appearance:root.appearance;unit:root.unit
            Rectangle {
                visible:parent.tabEntry && parent.modelData.id===root.activeId
                anchors.bottom:parent.bottom;anchors.horizontalCenter:parent.horizontalCenter
                width:parent.width*.7;height:Math.max(2,(root.style.borderWidth || 2)*root.unit)
                color:root.style.focusColor || root.appearance.focusColor || parent.selColor
            }
            selected:(root.engaged || root.highlighted) && root.selected===index
            onActivated:{if(!root.readOnly){root.engage();root.activate(index)}}
        }
    }
    Text {anchors.fill:parent;visible:!root.validGeometry;text:"Enlarge the menu or reduce its visible entries.";wrapMode:Text.WordWrap;color:root.appearance.textColor || "white";font.pixelSize:(root.style.labelSize || 20)*root.unit}
    Text {anchors.centerIn:parent;width:Math.max(0,parent.width-2*root.padding)
        visible:root.validGeometry && !root.entries.length;text:qsTr("Choose pages for this menu")
        horizontalAlignment:Text.AlignHCenter;wrapMode:Text.WordWrap;color:root.appearance.mutedColor || root.appearance.textColor || "white"
        font.pixelSize:(root.style.labelSize || 20)*root.unit}
}
