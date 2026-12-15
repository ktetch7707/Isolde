// StudioInspector.qml — remote-operable property editor (D-pad friendly). Views: fields, choices, artwork, crop, layout, apps, states, colorWheel.
import QtQuick
import QtQuick.Controls

Item {
    id:root
    objectName:"studioInspector"
    required property var session
    required property var page
    required property var options
    property var provider:null
    property var guideChannels: []
    property var channelSelection: []
    readonly property var playlistClient:view==="playlistSource" && provider && provider.playlistCatalog ? provider.playlistCatalog() : null
    required property var appearance
    property string pageId:""
    property var selectedIds:[]
    property bool pageMode:false
    property bool editorMode:false
    property string structureType:""
    property string structureId:""
    property var selectionRect:null
    property var framingGeometry:({})
    property string view:"tabs"
    property int tab:0
    property int selected:0
    property bool advanced:false
    property string fieldReturnView:"fields"
    property int headerGroup:-1
    readonly property var headerGroups:options.headerGroups || []
    readonly property var activeHeaderGroup:headerGroups[headerGroup] || ({keys:[]})
    property bool detailsOpen:false
    property bool simpleSwatch:false
    property int themeGroupIndex:0
    readonly property var simpleSettings:options.simpleStudio || ({})
    readonly property var allThemeGroups:simpleSettings.themeGroups || []
    readonly property var themeGroups:allThemeGroups.filter(group=>!group.advanced || root.advanced)
    readonly property var themeGroup:themeGroups[themeGroupIndex] || ({roles:[]})
    readonly property var allFields:((options.inspector || {}).fields || []).filter(f=>(!f.types || current && f.types.indexOf(current.componentType)>=0) && (!f.excludeTypes || !current || f.excludeTypes.indexOf(current.componentType)<0) && (!f.families || current && f.families.indexOf(current.family)>=0) && (!f.excludeFamilies || !current || f.excludeFamilies.indexOf(current.family)<0))
    // Only offer shelf label text when the shelf displays a label.
    function shelfFieldVisible(item, field) {
        if(!item || !["library","section"].includes(item.componentType))return field.key!=="libraryShowLabel"
        if(field.key==="musicChartDays")return (item.presentation || {}).libraryKind==="listeningchart"
        return field.key!=="visibleLabel" || effective(item,{scope:"presentation",key:"libraryShowLabel",type:"toggle"})
    }
    readonly property var simpleFields:(current && current.family==="page-panel" ? ["panelPageId"] : []).concat(simpleSettings.basicFields || []).map(key=>allFields.find(f=>f.key===key)).filter(f=>!!f && (!f.types || current && f.types.includes(current.componentType)) && shelfFieldVisible(current,f) && (f.key!=="customLogo" || current && ["button","image","launcher","action-tile","media-shelf"].indexOf(current.componentType)>=0) && (f.key!=="visibleLabel" || current && ["text","shape"].indexOf(current.componentType)<0) && (f.key!=="action" || current && ["button","image","action-tile","launcher"].indexOf(current.componentType)>=0))
    function themeColors(){
        const stored=((rawPage.theme || {}).colorTheme || {}).colors || (page.appearance.colorTheme || {}).colors || {}
        const result={}
        for(const group of allThemeGroups)result[group.id]=stored[group.id] || page.appearance[group.roles[0].key] || page.appearance.focusColor
        return result
    }
    function themeOverrides(group){return group.roles.filter(role=>(rawPage.theme || {})[role.key]!==undefined).length}
    function groupField(group){return {scope:"themeGroup",key:group.id,label:group.label,type:"color"}}
    function showDetails(){detailsOpen=true;view="tabs";fieldReturnView="fields";selected=0;advanced=false;simpleSwatch=false}
    function openBasicTab(name){detailsOpen=false;tab=tabs.indexOf(name);advanced=false;fieldReturnView="fields";view=name==="Header"?"headerGroups":"fields";headerGroup=-1;selected=0}
    // Resolve each submenu in its declared order so header settings stay grouped in both editor modes.
    function headerFields() {
        const available=((options.inspector || {}).pageFields || []).filter(field=>field.tab==="Header" && (!field.needsComposition || page && page.composition.enabled))
        return activeHeaderGroup.keys.map(key=>available.find(field=>field.key===key)).filter(field=>!!field)
    }
    // Match the renderer's fallback before toggling an individual control.
    function headerControlIds() {
        const composition=page.composition || {}
        return composition.headerControls || (composition.headerMode==="identity"?["search","settings"]:["settings","edit"])
    }
    property var buttonDraft: []
    // Offer only supported operations and live page button identities for each placed control strip.
    function panelChoices(){
        const family=current?.family
        const labels={"back":qsTr("Back"),"search":qsTr("Search"),"settings":qsTr("Settings"),"sources":qsTr("Sources"),
            "inputs":qsTr("Available inputs"),"volume-up":qsTr("Volume up"),"volume-down":qsTr("Volume down"),"mute":qsTr("Mute"),"profiles":qsTr("Profiles"),
            "all":qsTr("Clear filters"),"recent":qsTr("Recent"),"watched":qsTr("Watched"),"continue":qsTr("Continue"),
            "ascending":qsTr("Title A–Z"),"descending":qsTr("Title Z–A"),"play":qsTr("Play or resume"),
            "start":qsTr("Play from start"),"queue":qsTr("Add to queue"),"close":qsTr("Close")}
        const ids=family==="filter-bar"?["all","recent","watched","continue","ascending","descending"]:
            ["back","search","settings","sources","inputs","profiles","volume-down","mute","volume-up"].concat(
            ["dialog","drawer"].includes(family)?["play","start","queue","close"]:["details-panel","featured-panel"].includes(family)?["play","start","queue"]:[])
        const buttons=family==="filter-bar"?[]:(page?.items || []).filter(item=>item.componentType==="button" && item.actions?.length)
            .map(item=>({id:"button:"+item.id,label:item.name}))
        return ids.map(id=>({id:id,label:labels[id]})).concat(buttons)
    }
    readonly property var buttonCatalog: activeField.key==="panelControls"?panelChoices():activeField.key==="pageMenuPages"
        ? ((session && session.model && session.model.studioPages) || []).map(entry=>({id:entry.id,label:entry.name}))
            .concat([{id:":back",label:qsTr("Back")}],(page?.sections || []).map(section=>({id:":section:"+section.id,label:qsTr("Section · %1").arg(section.name)})))
        : activeField.scope==="composition"
        ? (options.headerButtonChoices || []).concat((page?.items || [])
            .filter(item=>item.componentType==="button" && item.actions && item.actions.length)
            .map(item=>({id:"button:"+item.id,label:item.name})))
        : (options.guide || {}).toolbar || []
    // Keep visible buttons in their authored order, followed by buttons available to add.
    readonly property var buttonRows: buttonDraft.map(id=>buttonCatalog.find(button=>button.id===id))
        .filter(Boolean).concat(buttonCatalog.filter(button=>!buttonDraft.includes(button.id)))
    // Edit a private list so Back cancels the entire change and Apply produces one undo entry.
    function beginButtonList() {
        const currentIds=pageMode ? headerControlIds() : local(current,activeField)
        const aliases=pageMode || ["pageMenuPages","panelControls"].includes(activeField.key) ? {} : (options.guide || {}).toolbarAliases || {}
        buttonDraft=Array.isArray(currentIds)
            ? Array.from(new Set(currentIds.map(id=>aliases[id] || id)))
            : buttonCatalog.map(button=>button.id).filter(id=>activeField.key!=="pageMenuPages" || !id.startsWith(":"))
        view="buttonList"
        selected=0
        message=""
    }
    // Preserve selection on the same button when toggling it moves the row between groups.
    function toggleDraftButton(id) {
        buttonDraft=buttonDraft.includes(id) ? buttonDraft.filter(button=>button!==id) : buttonDraft.concat(id)
        selected=buttonRows.findIndex(button=>button.id===id)
        message=""
    }
    // Move a visible button one position in the row the viewer will see.
    function moveDraftButton(direction) {
        const position=buttonDraft.indexOf(buttonRows[selected]?.id)
        const destination=position+direction
        if(position<0 || destination<0 || destination>=buttonDraft.length)return
        const order=buttonDraft.slice()
        order.splice(destination,0,order.splice(position,1)[0])
        buttonDraft=order
        selected=destination
    }
    // Keep a recovery control available on the page header before committing the draft.
    function applyButtonList() {
        if(pageMode && !buttonDraft.includes("settings") && !buttonDraft.includes("edit")){
            message=qsTr("Keep Settings or Edit Home in the header.")
            return
        }
        if(set(activeField,buttonDraft,false)){view=fieldReturnView;selected=returnSelection}
    }
    function applyScheme(index){
        const scheme=(simpleSettings.schemes || [])[index];if(!scheme)return
        const value={colorTheme:{schemaVersion:1,colors:scheme.colors}}
        for(const group of allThemeGroups)for(const role of group.roles)value[role.key]=null
        if(run("pagePatch",{scope:"theme",value:value})){view="theme";selected=0}
    }
    property string editingState:"base"
    property bool controlsShown:false
    property bool hiddenControls:false
    property string message:"Choose a group of properties. Changes affect the draft; Save changes saves them."
    property var activeField:({})
    property var choices:[]
    property var assets:[]
    property var appSelection:[]
    readonly property var appPicker:appPickerLoader.item
    property var layoutDraft:({})
    property var cropDraft:({})
    property var pendingAction:({})
    property string keyboardKind:""
    readonly property var recentColors:((session?session.document:{}).studioAppearance || {}).recentColors || []
    property var pickerAppearance:({})
    property var pickerThemeColors:[]
    property bool pickerMixed:false
    readonly property var colorPicker:colorLoader.item
    property bool colorTransactionActive:false
    property bool scalarTransactionActive:false
    property bool framingTransactionActive:false
    readonly property bool previewActive:colorTransactionActive || scalarTransactionActive || framingTransactionActive
    property real scalarDraft:0
    property real scalarOriginal:0
    property bool scalarPending:false
    property bool scalarResetChoice:false
    property int scalarControl:0
    property int scalarPreset:0
    property var scalarAppearance:({})
    readonly property real scalarUnit:Math.min(width/1280,height/720)*(scalarAppearance.typographyScale || 1)
    readonly property int scalarActionBase:(activeField.presets || []).length?2:1
    onSessionChanged:{colorTransactionActive=false;scalarTransactionActive=false;scalarPending=false;if(colorPicker)colorPicker.previewQueued=false;if(colorLoader)colorLoader.active=false}
    onVisibleChanged:if(!visible){if(colorTransactionActive)cancelColor();if(scalarTransactionActive)cancelScalar();if(framingTransactionActive)cancelFraming()}
    property string returnView:"fields"
    property int returnSelection:0
    property int keyboardSelection:0
    property string shellSurface: "search"
    readonly property var shellPolicy: ((rawPage.theme || {}).surfaceThemes || {})[shellSurface] || ({})
    readonly property var shellPreview: {
        const model = session ? (session.proposalModel || session.model) : null
        if (!model) return ({})
        const revision = session.document
        return model.surfaceAppearance(shellSurface, pageId)
    }
    readonly property bool pageHasSlots: (page && page.items || []).some(item => item.contentSlot && item.contentSlot.id)
    readonly property var tabs:editorMode?["Colors"]:pageMode?["Colors","Background","Layout","More","Header","Shell","Folder"].concat(pageHasSlots?["Slots"]:[]):structureType==="navigation"?["Content","Actions","More"]:structureType==="section"?["Content","Appearance","Layout","Actions","More"]:(["Content","Appearance","Layout","Accessibility","More"].concat(current && current.appCollection?["Folder"]:[])).concat(current && current.contentSlot?["Slots"]:[])
    readonly property var targets:!page?[]:structureType?((structureType==="section"?page.categories:page.composition.navigation) || []).filter(i=>i.id===structureId).map(i=>Object.assign({},i,{componentType:structureType})):(page.items || []).filter(i=>selectedIds.indexOf(i.id)>=0)
    readonly property var current:targets[0] || null
    readonly property var actions:session?session.availableActions:[]
    readonly property var panelPages:((session || {}).document || {}).pages
        ? session.document.pages.filter(entry=>entry.id!==pageId) : []
    readonly property var localPanels:(page && page.items || []).filter(item=>item.family==="page-panel")
    readonly property var localOverlays:(page?.items || []).filter(item=>!item.hidden && ["dialog","drawer"].includes(item.family))
    readonly property var allApps:actions.filter(a=>a.action && a.action.type==="launch-app" && (a.appType==="web" || a.appType==="desktop" || a.appType==="android"))
    readonly property var apps:allApps.filter(a=>!current || !current.appCollection || !current.appCollection.section || a.appSection===current.appCollection.section)
    readonly property var fields:((options.inspector || {})[editorMode?"studioFields":pageMode?"pageFields":"fields"] || []).filter(f=>f.tab===tabs[tab] && (!f.surface || f.surface===shellSurface) && (advanced || !pageMode && current && current.componentType==="library" && ["borderWidth","borderColor"].includes(f.key) || !f.advanced && (pageMode?(f.tab!=="Header" || (simpleSettings.basicHeader || []).indexOf(f.key)>=0) && (f.tab!=="Layout" || (simpleSettings.basicPageLayout || []).indexOf(f.key)>=0):f.tab!=="Appearance" || (simpleSettings.basicAppearance || []).indexOf(f.key)>=0)) && (!f.needsNamedPage || !!pageId) && (!f.needsComposition || page && page.composition.enabled) && (structureType!=="navigation" || f.key==="name" || f.key==="action") && (editingState==="base" || tabs[tab]!=="Appearance" || f.scope==="presentation" && ["surfaceColor","surfaceOpacity","labelColor","iconColor","focusColor","borderColor","borderWidth","focusWidth","radius","labelSize","labelBold","labelSurfaceColor"].indexOf(f.key)>=0) && (editorMode || pageMode || targets.length && targets.every(i=>shelfFieldVisible(i,f) && (!f.types || f.types.indexOf(i.componentType)>=0) && (!f.excludeTypes || f.excludeTypes.indexOf(i.componentType)<0 || (f.includeFamilies || []).indexOf(i.family)>=0) && (!f.families || f.families.indexOf(i.family)>=0) && (!f.excludeFamilies || f.excludeFamilies.indexOf(i.family)<0))))
    readonly property real unit:(appearance.typographyScale || 1)*Math.min(width/1280,height/720)
    readonly property real panelWidth:Math.min(width-48*unit,540*unit)
    readonly property real panelHeight:Math.min(height-48*unit,650*unit)
    readonly property bool roomRight:selectionRect && selectionRect.x+selectionRect.width+panelWidth+48*unit<=width
    readonly property bool roomLeft:selectionRect && selectionRect.x-panelWidth-48*unit>=0
    readonly property bool collapseNeeded:!pageMode && !!selectionRect && !roomRight && !roomLeft
    readonly property bool collapsed:(hiddenControls || collapseNeeded && !controlsShown) && view!=="keyboard"
    readonly property var rawPage:{const doc=session?session.document:{};return pageId?((doc.pages || []).find(p=>p.id===pageId) || {}).layout || {}:doc}
    signal closed()
    signal operation(string name)
    signal samplesChanged(bool enabled)
    function begin(asPage){editorMode=false;pageMode=asPage;structureType="";structureId="";detailsOpen=false;view="simple";fieldReturnView="simple";tab=0;selected=0;advanced=false;editingState="base";controlsShown=false;hiddenControls=false;message=""}
    function local(item,f){
        if(f.scope==="themeGroup")return themeColors()[f.key]
        if(pageMode && f.type==="sourcePolicy")return (rawPage.theme || {}).sourcePolicy
        if(editorMode)return ((session?session.document:{}).studioAppearance || {})[f.key]
        if(pageMode && f.scope==="surfaceTheme")return f.key==="surface"?shellSurface:f.key==="mode"?shellPolicy.mode:(shellPolicy.tokens || {})[f.key]
        if(pageMode){if(f.scope==="theme")return (rawPage.theme || {})[f.key];if(f.scope==="background")return ((rawPage.composition || {}).background || {})[f.key];if(f.scope==="headerStyle")return ((rawPage.composition || {}).header || {})[f.key];if(f.scope==="appGallery")return ((rawPage.composition || {}).appGallery || {})[f.key];return (rawPage.composition || {})[f.key]}
        if(f.scope==="folderGallery")return ((item.presentation || {}).appGallery || {})[f.key]
        if(f.scope==="presentation"){const p=item.presentation || {};return editingState==="base" || f.tab!=="Appearance"?p[f.key]:((p.states || {})[editingState] || {})[f.key]}
        if(f.scope==="appCollection")return (item.appCollection || {})[f.key]
        return f.scope==="accessibility"?(item.accessibility || {})[f.key]:item[f.key]
    }
    function effective(item,f){
        if(f.scope==="headerVisibility" && page)return headerControlIds().includes(f.controlId)
        if(f.scope==="themeGroup")return themeColors()[f.key]
        item=item || {}
        if(!page)return f.fallback!==undefined?f.fallback:""
        const value=local(item,f);if(value!==undefined)return value
        if((f.scope==="folderGallery" || f.scope==="appGallery") && f.type==="color")return page.appearance[f.key]
        if(f.scope==="folderGallery" && f.key==="title"){
            const style=item.presentation || {}, collection=item.appCollection || {}
            const pageGallery=(rawPage.composition || {}).appGallery || {}
            return style.galleryTitle || (style.folderOnly || collection.mode==="selected" || collection.section
                ? item.name || f.fallback : pageGallery.title || qsTr("More"))
        }
        if(pageMode && f.scope==="surfaceTheme")return f.key==="mode"?(shellSurface==="settings"?"home":"origin"):(shellPreview[f.key] === undefined ? f.fallback : shellPreview[f.key])
        if(editorMode)return (options.appearance || {})[f.key]
        if(pageMode){if(f.scope==="theme"){const group=themeGroups.find(g=>g.roles.some(r=>r.key===f.key));return page.appearance[f.key] || (group?themeColors()[group.id]:undefined)}if(f.scope==="background")return (options.backgroundDefaults || {})[f.key];if(f.scope==="headerStyle"){const defaults=(options.headerDefaults || {})[page.composition.headerMode==="identity"?"identity":"navigation"] || {};if(defaults[f.key]!==undefined)return defaults[f.key];if(f.key==="clockColor")return effective(item,{scope:"headerStyle",key:"textColor"});if(f.key==="textColor")return page.appearance.textColor;if(f.key==="focusColor")return page.appearance.focusColor;if(f.key==="backgroundColor")return page.appearance.surfaceColor}}
        else if(f.scope==="presentation"){
            const p=item.presentation || {};if(editingState!=="base" && p[f.key]!==undefined)return p[f.key]
            const section=!item.parentId?(page.categories || []).find(s=>s.id===item.categoryId):null
            if(section && section.presentation && section.presentation[f.key]!==undefined)return section.presentation[f.key]
            if(f.key==="fillEndColor")return effective(item,{scope:"presentation",key:"surfaceColor",fallback:page.appearance.surfaceColor})
            const key=f.key==="labelColor" || f.key==="bodyColor"?"textColor":f.key==="iconColor"?"textColor":f.key
            if(page.appearance[key]!==undefined)return page.appearance[key]
        }
        if(f.fallback!==undefined)return f.fallback
        if(f.type==="toggle")return false
        return ""
    }
    function mixed(f){if(pageMode || targets.length<2)return false;const value=JSON.stringify(effective(targets[0],f));return targets.some(i=>JSON.stringify(effective(i,f))!==value)}
    function summary(f){
        if(mixed(f))return "Mixed"
        const value=effective(current,f)
        if(f.key==="fixedMedia")return value?.type?qsTr("Pinned · %1").arg(current.name):qsTr("Follow binding or query")
        if(f.type==="panelPage"){const chosen=panelPages.find(entry=>entry.id===value);return chosen?chosen.name:qsTr("Choose a page")}
        if(f.type==="action"){
            const link=Array.isArray(value)?value[0]:value
            if(link?.type==="open-overlay")return localOverlays.find(item=>item.id===link.panelId)?.name || qsTr("Missing overlay")
            if(link && link.type==="show-page-in-panel"){
                const panel=localPanels.find(entry=>entry.id===link.panelId)
                const page=panelPages.find(entry=>entry.id===link.pageId)
                return panel && page ? qsTr("%1 in %2").arg(page.name).arg(panel.name) : qsTr("Choose a replacement page or panel")
            }
        }
        if(f.type==="guideChannels")return value ? qsTr("%1 selected").arg(String(value).split(",").length) : qsTr("All channels")
        if(f.type==="guideGroup")return value || qsTr("All groups")
        if(f.type==="historyApps")return value && value.length?"Local media + "+value.length+" selected app openings":"Local media only"
        if(f.type==="visibility")return current && current.hidden?"Hidden":"Visible"
        if(f.type==="lock")return current && current.locked?"Locked":"Unlocked"
        if(f.type==="action"){const av=Array.isArray(value)?(value.length>0?value[0]:{}):value;if(!av || !av.type)return "None";const named=actions.find(a=>Object.keys(a.action).every(k=>a.action[k]===av[k]));return named?named.name:"Unavailable link · choose a replacement"}
        if(f.type==="artwork")return value?"Managed image":"None"
        if(["geometry","layout","children","apps","order","crop","grid","header","typography","buttonList"].indexOf(f.type)>=0)return "Open…"
        if(f.type==="toggle" || f.type==="scrolling")return value?"On":"Off"
        if(f.type==="choice"){const named=(f.choices || []).find(entry=>entry && typeof entry==="object" && JSON.stringify(entry.value)===JSON.stringify(value));if(named)return named.name}
        if(f.type==="color")return local(current || {},f)===undefined?"Theme":"Custom"
        if(f.control==="slider" || f.control==="stepper")return Number((Number(value)*(f.displayScale || 1)).toFixed(2))+String(f.displayUnit || "")+(local(current || {},f)===undefined?" · Theme":"")
        const members=pageMode?[{}]:targets,overridden=members.filter(i=>local(i,f)!==undefined).length
        return String(value===undefined?"":value)+(overridden===0?" · Default":overridden===members.length?" · Custom":" · Mixed")
    }
    function run(op,args){
        const success=previewActive?session.previewCommand(op,args,pageId):session.execute(op,args,pageId)
        if(!success){message=session.errorString;if(colorTransactionActive)colorPicker.error=message;return false}
        message=previewActive?"":"Draft updated · nothing applied.";return true
    }
    function scalarText(value){return Number((value*(activeField.displayScale || 1)).toFixed(2))+String(activeField.displayUnit || "")}
    function beginScalar(){
        scalarOriginal=Number(effective(current,activeField));scalarDraft=scalarOriginal
        scalarAppearance=Object.assign({},appearance);scalarPending=false;scalarResetChoice=false;scalarControl=0;scalarPreset=0;scalarTransactionActive=true;view="scalar";message=""
    }
    function changeScalar(value,reset){
        if(!reset && (!Number.isFinite(value) || value<activeField.min || value>activeField.max)){message="Choose a value within the slider range.";return false}
        if(!reset)scalarDraft=value
        scalarResetChoice=reset;message=""
        if(!scalarPending){scalarPending=true;Qt.callLater(flushScalar)}
        return true
    }
    function flushScalar(){
        if(!scalarPending || !scalarTransactionActive)return
        scalarPending=false
        if(set(activeField,scalarDraft,scalarResetChoice) && scalarResetChoice)Qt.callLater(()=>{
            if(!scalarTransactionActive || !scalarResetChoice)return
            if(pageMode && activeField.scope==="theme")scalarDraft=Number(page.appearance[activeField.key])
            else if(pageMode && activeField.scope==="background")scalarDraft=Number((page.composition.background || {})[activeField.key]===undefined?(options.backgroundDefaults || {})[activeField.key]:(page.composition.background || {})[activeField.key])
            else scalarDraft=Number(effective(current,activeField))
        })
    }
    function cancelScalar(){scalarPending=false;if(session)session.cancelPreview();scalarTransactionActive=false;view=fieldReturnView;selected=returnSelection;message=""}
    function acceptScalar(){flushScalar();if(message)return;if(session.proposalModel && !session.acceptPreview()){message=session.errorString;return}scalarTransactionActive=false;view=fieldReturnView;selected=returnSelection;message="Draft updated · nothing applied."}
    function scalarCommand(command){
        if(command===inputManager.back){cancelScalar();return}
        const direction=command===inputManager.navigateRight?1:command===inputManager.navigateLeft?-1:0
        if(scalarControl===0 && direction){const next=Math.round((scalarDraft+direction*activeField.step)*10000)/10000;if(next>=activeField.min && next<=activeField.max)changeScalar(next,false);return}
        if(scalarControl===1 && scalarActionBase===2 && direction){scalarPreset=Math.max(0,Math.min(activeField.presets.length-1,scalarPreset+direction));return}
        if(direction && scalarControl>=scalarActionBase && scalarControl<=scalarActionBase+2){scalarControl=Math.max(scalarActionBase,Math.min(scalarActionBase+2,scalarControl+direction));return}
        if(command===inputManager.navigateDown)scalarControl=Math.min(scalarActionBase+3,scalarControl+1)
        else if(command===inputManager.navigateUp)scalarControl=Math.max(0,scalarControl-1)
        else if(command===inputManager.confirm){
            if(scalarControl===1 && scalarActionBase===2)changeScalar(activeField.presets[scalarPreset].value,false)
            else if(scalarControl===scalarActionBase)changeScalar(scalarDraft,true)
            else if(scalarControl===scalarActionBase+1)acceptScalar()
            else if(scalarControl===scalarActionBase+2)cancelScalar()
            else if(scalarControl===scalarActionBase+3)beginKeyboard("scalarNumber",scalarDraft*(activeField.displayScale || 1))
        }
    }
    function beginColor(){
        pickerMixed=mixed(activeField);pickerAppearance=Object.assign({},appearance)
        pickerThemeColors=[{name:"Background",value:page.appearance.backgroundStart},{name:"Surface",value:page.appearance.surfaceColor},{name:"Text",value:page.appearance.textColor},{name:"Focus",value:page.appearance.focusColor},{name:"Selected",value:page.appearance.selectedColor},{name:"Muted",value:page.appearance.mutedColor}].filter(entry=>!!entry.value)
        colorTransactionActive=true;colorLoader.active=true;view="colorWheel";selected=0
        colorPicker.begin(effective(current,activeField) || page.appearance.textColor)
    }
    function cancelColor(){if(colorPicker)colorPicker.previewQueued=false;if(session)session.cancelPreview();colorTransactionActive=false;view=fieldReturnView;selected=returnSelection;message="";colorLoader.active=false}
    function acceptColor(value,reset){
        if(colorPicker.error)return
        if(session.proposalModel && !(reset?session.acceptPreview():session.acceptColorPreview(value))){colorPicker.error=session.errorString;return}
        colorTransactionActive=false;view=fieldReturnView;selected=returnSelection;message="Draft updated · nothing applied.";colorLoader.active=false
    }
    function set(f,value,reset){
        if(f.scope==="headerVisibility"){
            const controls=headerControlIds().filter(id=>id!==f.controlId)
            const visible=reset?(page.composition.headerMode==="identity"?["search","settings"]:["settings","edit"]).includes(f.controlId):value
            if(visible)controls.push(f.controlId)
            if(!controls.includes("settings") && !controls.includes("edit")){message="Keep Settings or Edit Home in the header.";return false}
            return run("pagePatch",{scope:"composition",value:{headerControls:controls}})
        }
        if(f.scope==="themeGroup"){
            const colors=themeColors(),previous=colors[f.key];colors[f.key]=reset?(simpleSettings.schemes || [])[0].colors[f.key]:value
            const group=themeGroups.find(g=>g.id===f.key),patch={colorTheme:{schemaVersion:1,colors:colors}}
            if(!(rawPage.theme || {}).colorTheme)for(const role of group.roles)if((rawPage.theme || {})[role.key]===previous)patch[role.key]=null
            return run("pagePatch",{scope:"theme",value:patch})
        }
        if(editorMode){const appearance=Object.assign({},(session.document || {}).studioAppearance || {});if(reset)delete appearance[f.key];else appearance[f.key]=value;return run("studioAppearance",{value:appearance})}
        if(f.scope==="presentation" && f.key==="libraryView" && !pageMode && (value==="playlist" || (current.presentation || {}).libraryView==="playlist")){
            if(structureType==="section")return run("section",{kind:"presentation",id:structureId,value:Object.assign({},current.presentation || {},{libraryView:reset?"all":value,libraryValue:""})})
            return run("batch",{commands:targets.map(item=>({operation:"patch",arguments:{id:item.id,value:{presentation:{libraryView:reset?"all":value,libraryValue:""}}},pageId:pageId}))})
        }
        if(f.scope==="folderGallery")return run("batch",{commands:targets.map(item=>{
            const gallery=Object.assign({},(item.presentation || {}).appGallery || {})
            if(reset)delete gallery[f.key];else gallery[f.key]=value
            return {operation:"patch",arguments:{id:item.id,value:{presentation:{appGallery:gallery}}},pageId:pageId}
        })})
        if(f.scope==="appCollection")return run("batch",{commands:targets.map(item=>{
            const collection=Object.assign({},item.appCollection || {mode:"all",ids:[]});
            if(reset || value===undefined || value===null || value==="")delete collection[f.key];else collection[f.key]=value;
            return {operation:"patch",arguments:{id:item.id,value:{appCollection:collection}},pageId:pageId}
        })})
        if(structureType==="navigation")return run("navigation",{kind:"patch",id:structureId,value:{[f.key]:reset?null:value}})
        if(structureType==="section"){
            if(f.key==="name")return run("section",{kind:"rename",id:structureId,name:value})
            if(f.scope!=="presentation"){message="Choose a supported section property.";return false}
            const style=Object.assign({},current.presentation || {})
            if(editingState!=="base" && f.tab==="Appearance"){
                const states=Object.assign({},style.states || {}),state=Object.assign({},states[editingState] || {});if(reset)delete state[f.key];else state[f.key]=value;if(Object.keys(state).length)states[editingState]=state;else delete states[editingState];if(Object.keys(states).length)style.states=states;else delete style.states
            }else if(reset || f.key==="trailingAction" && value && !value.type)delete style[f.key];else style[f.key]=value
            return run("section",{kind:"presentation",id:structureId,value:style})
        }
        if(pageMode && f.scope==="surfaceTheme") {
            if(f.key==="surface"){shellSurface=reset?"search":value;return true}
            if(shellSurface==="settings" && pageId!==(session.document.homePageId || "")){message="Settings follows designated Home. Open Home to edit its Settings theme.";return false}
            const policies=Object.assign({},(rawPage.theme || {}).surfaceThemes || {})
            const policy=Object.assign({schemaVersion:1,mode:shellSurface==="settings"?"home":"origin"},policies[shellSurface] || {})
            if(f.key==="mode"){
                if(reset)delete policies[shellSurface]
                else {policy.mode=value;if(value!=="custom")delete policy.tokens;policies[shellSurface]=policy}
            } else {
                const tokens=Object.assign({},policy.tokens || {})
                if(reset)delete tokens[f.key];else tokens[f.key]=value
                policy.mode="custom";policy.tokens=tokens;policies[shellSurface]=policy
            }
            return run("pagePatch",{scope:"theme",value:{surfaceThemes:Object.keys(policies).length?policies:null}})
        }
        if(pageMode && f.scope==="theme" && fieldReturnView==="themeRoles" && reset){return run("pagePatch",{scope:"theme",value:{colorTheme:{schemaVersion:1,colors:themeColors()},[f.key]:null}})}
        if(pageMode){let scope=f.scope,key=f.key,change=value
            if(scope==="appGallery"){scope="composition";key="appGallery";change=Object.assign({},(rawPage.composition || {}).appGallery || {});if(reset)delete change[f.key];else change[f.key]=value}
            if(scope==="headerStyle"){scope="composition";key="header";change=Object.assign({},(rawPage.composition || {}).header || {});if(reset)delete change[f.key];else change[f.key]=value}
            if(scope==="background"){scope="composition";key="background";change=Object.assign({},options.backgroundDefaults || {},page.composition.background || {});if(reset)delete change[f.key];else change[f.key]=value}
            if(run("pagePatch",{scope:scope==="theme"?"theme":"composition",value:{[key]:reset && f.scope!=="appGallery" && f.scope!=="headerStyle" && (f.scope!=="background" || f.key==="mode")?null:change}}))return true
            return false
        }
        let patch={}
        if(f.scope==="presentation" && editingState!=="base" && f.tab==="Appearance"){
            const commands=targets.map(item=>{const states=Object.assign({},(item.presentation || {}).states || {}),state=Object.assign({},states[editingState] || {});if(reset)delete state[f.key];else state[f.key]=value;if(Object.keys(state).length)states[editingState]=state;else delete states[editingState];return {operation:"patch",arguments:{id:item.id,value:{presentation:{states:Object.keys(states).length?states:null}}},pageId:pageId}})
            return run("batch",{commands:commands})
        }
        if(f.scope==="presentation" || f.scope==="accessibility")patch[f.scope]={[f.key]:reset?null:value};else patch[f.key]=reset?null:value
        return run("patch",{ids:selectedIds,value:patch})
    }
    // Store only the typed action and editable caption, leaving provider metadata in Kodi.
    function saveMediaChoice(action){
        let saved=false
        if(activeField.key==="fixedMedia"){
            const title=String(media.labels[media.selected] || current.name).trim().slice(0,80)
            saved=run("patch",{ids:selectedIds,value:{name:title,presentation:{fixedMedia:Object.assign({schemaVersion:1},action)}}})
        }else saved=set(activeField,action,false)
        if(saved){view=fieldReturnView;selected=returnSelection}
    }
    function reset(f){if(["geometry","layout","apps","children","order","crop","grid","header"].indexOf(f.type)>=0){message="This operation has explicit controls; Back returns.";return}set(f,null,true)}
    function adjust(f,direction){
        if(f.type==="number"){const value=Number(effective(current,f)),number=Math.round((value+direction*f.step)*1000)/1000;if(!Number.isFinite(number) || number<f.min || number>f.max){message="Choose "+f.min+"–"+f.max+" for "+f.label+".";return}set(f,number,false)}
        else if(f.type==="toggle")set(f,!effective(current,f),false)
    }
    function openChoices(entries){choices=entries;view="choices";selected=0;if(!entries.length)message="No configured choices are available. Add the corresponding page, tab or source first. Back returns without changes."}
    // Change the shelf view and its source in one draft transaction so they cannot diverge.
    function applyLibrarySource(kind, value) {
        const source = {libraryView:kind, libraryValue:value}
        const saved = structureType === "section"
            ? run("section", {kind:"presentation", id:structureId, value:Object.assign({}, current.presentation || {}, source)})
            : run("batch", {commands:targets.map(target=>({
                operation:"patch", arguments:{id:target.id,value:{presentation:source}}, pageId:pageId
            }))})
        if (saved) { view = fieldReturnView; selected = returnSelection }
    }
    function beginKeyboard(kind,value){keyboardKind=kind;returnView=view;keyboardSelection=selected;keyboard.value=String(value===undefined?"":value);keyboard.selectedIndex=0;view="keyboard"}
    function cancelFraming(){session.cancelPreview();framingTransactionActive=false;view=fieldReturnView;selected=returnSelection;message=""}
    function framingPreview(value){
        if(pageMode){const background=Object.assign({},options.backgroundDefaults || {},page.composition.background || {},value);run("pagePatch",{scope:"composition",value:{background:background}})}
        else run("patch",{ids:selectedIds,value:{presentation:value}})
    }
    function acceptFraming(){if(message && message!=="Draft updated · nothing applied.")return;if(session.proposalModel && !session.acceptPreview()){message=session.errorString;return}framingTransactionActive=false;view=fieldReturnView;selected=returnSelection;message="Draft updated · nothing applied."}
    function pickArtwork(source){const relative=session.stageArtwork(source);if(!relative){message=session.errorString;return}if(set(activeField,relative,false)){view=fieldReturnView;selected=returnSelection;message="Artwork staged privately. Apply publishes it; cancel/discard leaves the applied profile unchanged."}}
    function activateField(f){
        if(targets.length>1 && ["geometry","layout","children","apps","order","grid","replaceComponent","buttonList"].indexOf(f.type)>=0){message="Choose one component for this structural operation. Shared appearance and links can edit all selected items.";return}
        activeField=f;returnSelection=selected
        if(f.type==="buttonList"){beginButtonList();return}
        if(f.type==="ambientVideo"){
            const model=session.model
            const clips=model?model.ambientMediaChoices("video",""):[]
            openChoices([{name:qsTr("Clear video"),value:""}].concat(clips.map(clip=>({name:clip.name,value:clip.id}))))
            if(model)message=qsTr("Choose a local MP4, WebM or OGV in %1.").arg(model.ambientMediaDirectory())
            return
        }
        if(f.key==="ambientAlbum"){
            beginKeyboard("text",effective(current,f))
            if(session.model)message=qsTr("Choose a folder within %1. Leave blank to use that folder.").arg(session.model.ambientMediaDirectory())
            return
        }
        if(f.type==="panelPage"){
            openChoices(panelPages.map(entry=>({name:entry.name,value:entry.id})))
            return
        }
        if(f.type==="guideGroup"){
            const groups=Array.from(new Set(guideChannels.flatMap(channel=>channel.groups || []))).sort()
            openChoices([{name:qsTr("All groups"),value:""}].concat(groups.map(group=>({name:group,value:group}))))
            if(!groups.length)message=qsTr("No channel groups are available. Back keeps the current group.")
            return
        }
        if(f.type==="guideChannels"){
            channelSelection=String(effective(current,f) || "").split(",").map(id=>id.trim()).filter(Boolean)
            view="guideChannels";selected=0
            message=guideChannels.length ? qsTr("Choose channels, then confirm your selection.") : qsTr("No channels are available. Back keeps the current selection.")
            return
        }
        if(f.type==="sourcePolicy"){
            if(pageId!==(session.document.homePageId || "")){message="Display policy belongs to designated Home. Open Home's Header controls.";return}
            view="sourcePolicy";return
        }
        if(f.type==="replaceComponent"){openChoices((options.replacementChoices || []).map(entry=>({name:entry.name,value:entry.type,kind:"replacement"})));return}
        if(f.type==="number"){beginScalar();return}
        if(f.type==="text"){beginKeyboard(f.type,effective(current,f));return}
        if(f.type==="toggle"){adjust(f,1);return}
        if(f.type==="choice"){openChoices(f.choices.filter(value=>f.scope!=="surfaceTheme" || f.key!=="mode" || shellSurface!=="settings" || value.value!=="origin").map(value=>value && typeof value==="object"?value:({name:value,value:value})));return}
        if(f.type==="color"){beginColor();return}
        if(f.key==="fixedMedia"){
            if(!media.collections.length){message=qsTr("Choose a Kodi collection first, or link a shelf in Item bindings.");return}
            media.libraryKind=current.presentation?.libraryKind==="shows"?"shows":"movies"
            media.selected=0;view="mediaAction";return
        }
        if(f.type==="action"){view="actionPicker";return}
        if(f.type==="typography"){openChoices((options.inspector.typePresets || []).map(p=>({name:p.name,value:p.value,kind:"typography"})));return}
        if(f.type==="artwork"){assets=session.artworkChoices();view="artwork";selected=0;return}
        if(f.type==="crop"){message="";framingTransactionActive=true;view="framing";return}
        if(f.type==="repair"){openChoices(session.sourceChoices(current.id,pageId).map(c=>({name:c.name || c.label || c.id,value:c.id,kind:"repair"})));return}
        if(f.type==="section"){openChoices([{name:"Uncategorized",value:""}].concat((page.categories || []).map(c=>({name:c.name,value:c.id}))));return}
        if(f.type==="source"){
            const style=current.presentation || {}
            if(style.libraryKind==="games"){
                openChoices([{name:qsTr("Search games…"),kind:"libraryText",sourceView:"search"},
                             {name:qsTr("Enter a platform name…"),kind:"libraryText",sourceView:"platform"}])
                return
            }
            if(style.libraryView==="playlist"){view="playlistSource";selected=0;message="Choose a video playlist saved in Kodi. Refresh retries unavailable Kodi; Back keeps the draft unchanged.";return}
            const collections=actions.filter(a=>a.action && a.action.type==="open-collection")
            openChoices([{name:"Kodi playlists…",kind:"playlist"}]
                .concat(collections.map(a=>({name:a.name,value:a.action.collectionId,kind:"collection"})))
                .concat([{name:qsTr("Search titles…"),kind:"libraryText",sourceView:"search"},
                         {name:qsTr("Enter a genre name…"),kind:"libraryText",sourceView:"genre"},
                         {name:qsTr("Enter a tag name…"),kind:"libraryText",sourceView:"tag"}]))
            return
        }
        if(f.type==="header"){openChoices((options.headerChoices || []).map(entry=>({name:entry.name,value:entry.value})));return}
        if(f.type==="appGroup"){
            const groups=Array.from(new Set(allApps.map(a=>a.appSection).filter(s=>!!s && s.length<=80))).sort();
            const currentGroup=(current.appCollection || {}).section;if(currentGroup && groups.indexOf(currentGroup)<0)groups.unshift(currentGroup);
            openChoices([{name:"All app groups",value:""}].concat(groups.map(s=>({name:s,value:s}))));
            message="Filters this collection. Selected app membership is kept.";return
        }
        if(f.type==="tab"){openChoices((page.composition.navigation || []).map(t=>({name:t.name,value:t.id})));return}
        if(f.type==="layout"){operation("groupLayout");return}
        if(f.type==="historyApps"){appSelection=(effective(current,f) || []).slice();view="historyApps";selected=0;message="Opt in to managed app openings from this session. No service viewing history, account data or browser history is read. Clear selects local media only.";return}
        if(f.type==="apps"){const ids=new Set(selectedIds);appSelection=current.appCollection?(current.appCollection.ids || []).slice():(page.items || []).filter(i=>ids.has(i.parentId) && i.appId).map(i=>i.appId);view="apps";selected=0;message="Choosing apps replaces this bar's contents as one undoable change.";return}
        if(f.type==="visibility"){run("batch",{commands:targets.map(i=>({operation:"state",arguments:{id:i.id,key:"hidden",value:!current.hidden},pageId:pageId}))});return}
        if(f.type==="lock"){run("batch",{commands:targets.map(i=>({operation:"state",arguments:{id:i.id,key:"locked",value:!current.locked},pageId:pageId}))});return}
        operation(f.type)
    }
    function labels(){
        if(view==="headerGroups")return headerGroups.map(group=>group.label)
        if(view==="headerFields")return headerFields().map(field=>field.label+": "+summary(field)).concat(["Back to header groups"])
        if(view==="simple")return pageMode?["Theme colors","Background","Header","Page layout","Advanced page settings","More folder"].concat(pageHasSlots?[qsTr("Content slots")]:[]):simpleFields.map(f=>f.label+": "+summary(f)).concat(["Style","Size & layout","Advanced component settings"],current && current.appCollection?["Folder appearance"]:[],["Focus directions","Item bindings"])
        if(view==="theme")return themeGroups.map(g=>g.label+(themeOverrides(g)?" · "+themeOverrides(g)+" custom colors":" · Linked")).concat(["Color schemes","Advanced colors","Back"])
        if(view==="themeRoles")return themeGroup.roles.map(r=>r.label+" · "+((rawPage.theme || {})[r.key]===undefined?"Uses "+themeGroup.label:"Custom")).concat(["Use theme color for this group","Back"])
        if(view==="schemes")return (simpleSettings.schemes || []).map(s=>s.name).concat(["Cancel"])
        if(view==="stylePresets")return (simpleSettings.stylePresets || []).map(p=>p.name).concat(["Customize style…","Back"])

        if(view==="tabs")return tabs.map(t=>pageMode && t==="Shell"?"Interface appearance":pageMode && t==="More"?"Page links and sections":!pageMode && t==="Layout"?"Size & layout":!pageMode && t==="Actions"?"Action":t)
        if(view==="fields"){
            if(tabs[tab]==="More")return pageMode?["Navigation tabs","Sections","Movies destination","Shows destination","Close controls"]:structureType?["Move earlier","Move later","Remove…",...(structureType==="navigation"?["Visible sections…"]:[]),"Close controls"]:["Duplicate","Remove…","Move before…","Move after…","Move to section…","Move to group…","Select / deselect for grouping","Edit group contents","Show design samples for empty media","Close controls"]
            return fields.map(f=>f.label+": "+summary(f)).concat([advanced?"Hide advanced controls":"Show advanced controls",...(tabs[tab]==="Appearance"?["Appearance state: "+editingState]:[]),"Back to property groups"])
        }
        if(view==="choices")return choices.map(c=>c.name)
        if(view==="buttonList")return buttonRows.map(button=>
            buttonDraft.includes(button.id)?qsTr("%1. %2").arg(buttonDraft.indexOf(button.id)+1).arg(button.label)
                :qsTr("%1 · Hidden").arg(button.label)).concat(activeField.key==="pageMenuPages"
                    ?[qsTr("Use these pages"),qsTr("Follow all pages")]:[qsTr("Use these buttons")])
        if(view==="guideChannels")return [qsTr("All channels"),qsTr("Use %1 selected channels").arg(channelSelection.length)].concat(
            guideChannels.map(channel=>(channelSelection.includes(channel.id)?"✓ ":"□ ")
                +(channel.number ? channel.number+" · " : "")+(channel.name || channel.label || qsTr("Unnamed channel"))))
        if(view==="playlistSource")return ["Refresh Kodi playlists"].concat(playlistClient?(playlistClient.items || []).map(i=>i.title || i.playlistName):[])
if(view==="colorWheel")return ["Back"]
        if(view==="artwork")return [pageMode?"Import local PNG / JPEG…":"Import local PNG / JPEG / GIF…","Clear image"].concat(assets.map(a=>a.name+" · "+a.width+" × "+a.height))
        if(view==="crop")return ["Fit: "+effective(current,{scope:pageMode?"background":"presentation",key:"artFit",fallback:"cover"}),"Focal X: "+effective(current,{scope:pageMode?"background":"presentation",key:"artFocalX",fallback:.5}),"Focal Y: "+effective(current,{scope:pageMode?"background":"presentation",key:"artFocalY",fallback:.5}),"Zoom: "+effective(current,{scope:pageMode?"background":"presentation",key:"artZoom",fallback:1}),"Pixel crop…","Use full artwork","Back"]
        if(view==="pixelCrop")return ["Left: "+cropDraft.x,"Top: "+cropDraft.y,"Width: "+cropDraft.width,"Height: "+cropDraft.height,"Use this crop","Cancel"]
        if(view==="layout")return ["Layout: "+layoutDraft.mode,"Columns: "+layoutDraft.columns,"Rows: "+layoutDraft.rows,"Gap: "+layoutDraft.gap,"Padding: "+layoutDraft.padding,"Visible columns: "+(layoutDraft.visibleColumns || layoutDraft.columns),"Wrap navigation: "+(layoutDraft.wrap?"On":"Off"),"Use this arrangement","Cancel"]
        if(view==="apps")return ["All installed apps","Use "+appSelection.length+" selected apps"].concat(apps.map(a=>(appSelection.indexOf(a.action.appId)>=0?"✓ ":"□ ")+a.name))
        if(view==="states")return ["Default","Normal","Focused","Selected","Pressed","Disabled","Unavailable",
            "Active / current","Loading","Empty","Error","Open / expanded","Pending","Succeeded","Playing","Paused",
            "Buffering","Ended","In progress","Completed","Checked","Indeterminate","Offline","Stale","Hovered",
            "Focused and selected","Refreshing with focus","Focused and active","Focused and checked","Focused current paused item","Loading with stale content"]
        return []
    }
    function activate(){
        if(view==="buttonList"){
            if(buttonRows[selected])toggleDraftButton(buttonRows[selected].id)
            else if(activeField.key==="pageMenuPages" && selected===buttonRows.length+1){
                if(set(activeField,undefined,true)){view=fieldReturnView;selected=returnSelection}
            }
            else applyButtonList()
            return
        }
        if(view==="guideChannels"){
            if(selected<2){
                if(selected===1 && !channelSelection.length){message=qsTr("Select a channel or choose All channels.");return}
                if(set(activeField,selected===0?"":channelSelection.join(","),false)){view=fieldReturnView;selected=returnSelection}
                return
            }
            const channel=guideChannels[selected-2]
            if(!channel)return
            if(channelSelection.includes(channel.id))channelSelection=channelSelection.filter(id=>id!==channel.id)
            else if(channelSelection.length<128)channelSelection=channelSelection.concat([channel.id])
            else message=qsTr("Choose up to 128 channels.")
            return
        }
        if(view==="headerGroups"){headerGroup=selected;view="headerFields";selected=0;return}
        if(view==="headerFields"){
            const field=headerFields()[selected]
            if(field){fieldReturnView="headerFields";activateField(field)}
            else {view="headerGroups";selected=headerGroup}
            return
        }
        if(view==="simple"){
            if(pageMode){
                if(selected===0){view="theme";selected=0}
                else if(selected===1)openBasicTab("Background")
                else if(selected===2)openBasicTab("Header")
                else if(selected===3)openBasicTab("Layout")
                else if(selected===5)openBasicTab("Folder")
                else if(selected===6 && pageHasSlots){view="slotInspector";tab=tabs.indexOf("Slots")}
                else showDetails()
                return
            }
            if(selected<simpleFields.length){fieldReturnView="simple";activateField(simpleFields[selected]);return}
            if(selected===simpleFields.length){view="stylePresets";selected=0;return}
            if(selected===simpleFields.length+1){operation("geometry");return}
            if(selected===simpleFields.length+3 && current && current.appCollection){openBasicTab("Folder");return}
            const firstLink=simpleFields.length+(current?.appCollection?4:3)
            if(selected>=firstLink){operation(selected===firstLink?"focusDirections":"dataBindings");return}
            showDetails();return
        }
        if(view==="theme"){
            if(selected<themeGroups.length){themeGroupIndex=selected;if(simpleSwatch){fieldReturnView="theme";activateField(groupField(themeGroup))}else{view="themeRoles";selected=0}return}
            if(selected===themeGroups.length){view="schemes";selected=0;return}
            if(selected===themeGroups.length+1){openBasicTab("Colors");advanced=true;return}
            view="simple";selected=0;return
        }
        if(view==="themeRoles"){
            if(selected<themeGroup.roles.length){const role=themeGroup.roles[selected];fieldReturnView="themeRoles";activateField({scope:"theme",key:role.key,label:role.label,type:"color"});return}
            if(selected===themeGroup.roles.length){const value={colorTheme:{schemaVersion:1,colors:themeColors()}};for(const role of themeGroup.roles)value[role.key]=null;run("pagePatch",{scope:"theme",value:value});return}
            view="theme";selected=themeGroupIndex;simpleSwatch=false;return
        }
        if(view==="schemes"){if(selected<(simpleSettings.schemes || []).length)applyScheme(selected);else{view="theme";selected=themeGroups.length}return}
        if(view==="stylePresets"){
            const presets=simpleSettings.stylePresets || []
            if(selected<presets.length){const patch=Object.assign({},presets[selected].presentation);if(selected===0)for(const f of allFields)if(f.tab==="Appearance" && f.scope==="presentation")patch[f.key]=null;if(run("patch",{ids:selectedIds,value:{presentation:patch}}))message="Style updated. Content and size are kept.";return}
            if(selected===presets.length)openBasicTab("Appearance");else{view="simple";selected=simpleFields.length}return
        }

        if(view==="playlistSource"){
            if(!playlistClient){message="Kodi unavailable. Back returns without changes.";return}
            if(selected===0){provider.refresh(playlistClient);message=playlistClient.status;return}
            const item=(playlistClient.items || [])[selected-1];if(!item)return
            applyLibrarySource("playlist",item.playlistName);return
        }
        if(view==="tabs"){tab=selected;selected=0;fieldReturnView="fields";view=tabs[tab]==="Header"?"headerGroups":tabs[tab]==="Slots"?"slotInspector":"fields";headerGroup=-1;return}
        if(view==="fields"){
            if(tabs[tab]==="More"){
                const operations=pageMode?["navigation","sections","moviePage","showsPage","close"]:structureType?["structureEarlier","structureLater","structureRemove",...(structureType==="navigation"?["navSections"]:[]),"close"]:["duplicate","remove","orderBefore","orderAfter","destination","groupDestination","selectGroup","contents","samples","close"]
                if(operations[selected]==="close")closed();else if(operations[selected]==="samples"){samplesChanged(true);message="Design samples are editor-only and never saved as media or progress."}else operation(operations[selected]);return
            }
            if(selected===fields.length){advanced=!advanced;selected=0;return}
            if(tabs[tab]==="Appearance" && selected===fields.length+1){view="states";selected=0;return}
            if(selected>=fields.length){view=detailsOpen?"tabs":"simple";selected=detailsOpen?tab:0;return}
            activateField(fields[selected]);return
        }
        if(view==="states"){editingState=["base","normal","focused","selected","pressed","disabled","unavailable",
            "active","loading","empty","error","open","pending","succeeded","playing","paused","buffering","ended",
            "in-progress","completed","checked","indeterminate","offline","stale","hovered",
            "focused+selected","focused+loading","focused+active","focused+checked","focused+active+paused","loading+stale"][selected];view="fields";selected=0;return}
if(view==="colorWheel"){view=fieldReturnView;selected=returnSelection;return}
        if(view==="choices"){
            const entry=choices[selected];if(!entry)return
            if(entry.kind==="replacement"){operation("replace:"+entry.value);return}
            if(entry.kind==="playlist"){view="playlistSource";selected=0;message="Choose a video playlist saved in Kodi. Back keeps the source unchanged.";return}
            if(entry.kind==="panelTarget"){
                const panelId=entry.value
                openChoices(panelPages.map(entry=>({name:entry.name,kind:"panelDestination",
                    value:{type:"show-page-in-panel",panelId:panelId,pageId:entry.id}})))
                message=qsTr("Choose the page to show in the panel.")
                return
            }
            if(entry.kind==="collection"){applyLibrarySource("collection",entry.value);return}
            if(entry.kind==="libraryText"){
                const style=current.presentation || {}
                beginKeyboard("library:"+entry.sourceView,style.libraryView===entry.sourceView?style.libraryValue:"")
                return
            }
            if(entry.needsMedia){media.libraryKind=entry.needsMedia;media.selected=0;view="mediaAction";return}
            if(entry.kind==="repair" || activeField.type==="section"){if(run(entry.kind==="repair"?"repairSource":"assignSection",Object.assign({id:current.id},entry.kind==="repair"?{sourceId:entry.value}:{categoryId:entry.value}))){view=fieldReturnView;selected=returnSelection}return}
            if(entry.kind==="custom" || entry.kind==="text"){beginKeyboard("text","");return}
            if(entry.kind==="reset"){if(set(activeField,null,true)){view=fieldReturnView;selected=returnSelection}return}
            if(entry.kind==="typography"){if(structureType==="section"?run("section",{kind:"presentation",id:structureId,value:Object.assign({},current.presentation || {},entry.value)}):run("patch",{ids:selectedIds,value:{presentation:entry.value}})){view=fieldReturnView;selected=returnSelection}return}
            if(entry.needsTarget){pendingAction=entry.value;beginKeyboard("target","");return}
            if(set(activeField,entry.value,false)){view=fieldReturnView;selected=returnSelection}return
        }
        if(view==="artwork"){if(selected===0)view="imageBrowser";else if(selected===1){if(set(activeField,null,true)){view=fieldReturnView;selected=returnSelection}}else pickArtwork(assets[selected-2].source);return}
        if(view==="crop"){
            if(selected<4){const f=cropField(selected);if(selected===0)set(f,effective(current,f)==="cover"?"contain":"cover",false);else beginKeyboard("cropNumber",effective(current,f));return}
            if(selected===4){if(assetProbe.status!==Image.Ready){message="Choose a readable image before cropping.";return}cropDraft=Object.assign({x:0,y:0,width:assetProbe.sourceSize.width,height:assetProbe.sourceSize.height},effective(current,{scope:pageMode?"background":"presentation",key:"imageCrop"}) || {});view="pixelCrop";selected=0;return}
            if(selected===5){set({scope:pageMode?"background":"presentation",key:"imageCrop",type:"crop"},null,true);return}view=fieldReturnView;selected=returnSelection;return
        }
        if(view==="pixelCrop"){
            if(selected===5){view="crop";selected=4;return}
            if(selected<4){beginKeyboard("pixel",cropDraft[["x","y","width","height"][selected]]);return}
            if(cropDraft.x+cropDraft.width>assetProbe.sourceSize.width || cropDraft.y+cropDraft.height>assetProbe.sourceSize.height){message="The crop exceeds the image bounds. Adjust it or Cancel.";return}
            if(set({scope:pageMode?"background":"presentation",key:"imageCrop",type:"crop"},cropDraft,false)){view="crop";selected=4}return
        }
        if(view==="layout"){
            if(selected===8){view=fieldReturnView;selected=returnSelection;return}
            if(selected===7){if(run("childLayout",{id:current.id,value:layoutDraft})){view=fieldReturnView;selected=returnSelection}return}
            adjustLayout(1);return
        }
        if(view==="apps"){
            if(selected<=1){if(run("setApps",{id:current.id,mode:selected===0?"all":"selected",apps:appSelection})){view=fieldReturnView;selected=returnSelection}return}
            const id=apps[selected-2].action.appId,next=appSelection.slice(),index=next.indexOf(id);if(index>=0)next.splice(index,1);else if(next.length<128)next.push(id);else{message="Choose up to 128 apps.";return}appSelection=next
        }
    }
    function cropField(index){return {scope:pageMode?"background":"presentation",key:["artFit","artFocalX","artFocalY","artZoom"][index],fallback:index===0?"cover":index===3?1:.5,min:index===3?1:0,max:index===3?8:1,step:index===3?.1:.05,type:index===0?"choice":"number"}}
    function adjustLayout(direction){
        let next=Object.assign({},layoutDraft)
        if(selected===0){const modes=["grid","row","column"],index=modes.indexOf(next.mode)+direction;if(index>=0 && index<modes.length)next.mode=modes[index];if(next.mode!=="row"){delete next.visibleColumns;delete next.wrap}}
        else if(selected===6)next.wrap=!next.wrap
        else if(selected<6){const key=["","columns","rows","gap","padding","visibleColumns"][selected],n=(next[key]===undefined?next.columns:next[key])+direction,min=selected<3 || selected===5?1:0,max=selected===1 || selected===5?(next.mode==="row"?128:16):selected===2?10:100;if(n<min || n>max){message="Choose "+min+"–"+max+".";return}next[key]=n}
        layoutDraft=next
    }
    function chooseAction(entry){
        if(entry.localPanel){
            openChoices(localPanels.map(panel=>({name:panel.name,value:panel.id,kind:"panelTarget"})))
            message=qsTr("Choose the panel this button will change.")
            return
        }
        if(entry.needsMedia){media.libraryKind=entry.needsMedia;media.selected=0;view="mediaAction";return}
        if(entry.needsTarget){pendingAction=entry.action;beginKeyboard("target","");return}
        if(set(activeField,entry.action || {},false)){view=fieldReturnView;selected=returnSelection}
    }
    function handleCommand(command){
        if(view==="sourcePolicy"){if(sourcePolicyEditor.item)sourcePolicyEditor.item.handleCommand(command);return}
        if(view==="framing"){if(framingLoader.item)framingLoader.item.handleCommand(command);return}
        if(view==="imageBrowser"){if(artworkBrowser.item)artworkBrowser.item.handleCommand(command);return}
        if(view==="actionPicker"){if(actionLoader.item)actionLoader.item.handleCommand(command);return}
        if(view==="apps" || view==="historyApps"){if(appPicker)appPicker.handleCommand(command);return}
        if(view==="scalar"){scalarCommand(command);return}
        if(view==="colorWheel"){colorPicker.handleCommand(command);return}
        if(view==="mediaAction"){media.handleCommand(command);return}
        if(view==="slotInspector"){slotInspector.handleCommand(command);return}
        if(view==="keyboard"){keyboard.handleCommand(command);return}
        if(collapsed){if(command===inputManager.back)closed();else if(command===inputManager.confirm){controlsShown=true;hiddenControls=false;}return}
        if(command===inputManager.back){
            if(view==="headerFields"){view="headerGroups";selected=headerGroup;return}
            if(view==="headerGroups"){view=detailsOpen?"tabs":"simple";selected=detailsOpen?tab:2;return}
            if(view==="simple"){closed();return}
            if(view==="themeRoles"){view="theme";selected=themeGroupIndex;simpleSwatch=false;return}
            if(view==="theme" || view==="stylePresets"){view="simple";selected=0;return}
            if(view==="schemes"){view="theme";selected=themeGroups.length;return}
            if(view==="tabs"){view="simple";selected=0;return}if(view==="fields"){view=detailsOpen?"tabs":"simple";selected=detailsOpen?tab:0}else if(view==="pixelCrop"){view="crop";selected=4}else{view=fieldReturnView;selected=returnSelection}return}
        if(command===inputManager.search){hiddenControls=!hiddenControls;return}
        if(command===inputManager.menu && view==="fields" && fields[selected]){reset(fields[selected]);return}
        if(command===inputManager.menu && view==="headerFields" && headerFields()[selected]){reset(headerFields()[selected]);return}
        if(view==="theme" && selected<themeGroups.length && (command===inputManager.navigateLeft || command===inputManager.navigateRight)){simpleSwatch=command===inputManager.navigateRight;return}
        if(command===inputManager.confirm){activate();return}
        const direction=command===inputManager.navigateRight?1:command===inputManager.navigateLeft?-1:0
        if(direction && view==="buttonList"){moveDraftButton(direction);return}
        if(direction && view==="fields" && fields[selected] && (fields[selected].control==="slider" || fields[selected].control==="stepper")){activeField=fields[selected];returnSelection=selected;beginScalar();scalarCommand(command);return}
        if(direction && view==="fields" && fields[selected] && ["number","toggle"].indexOf(fields[selected].type)>=0){adjust(fields[selected],direction);return}
        if(direction && view==="crop" && selected>0 && selected<4){adjust(cropField(selected),direction);return}
        if(direction && view==="layout" && selected<7){adjustLayout(direction);return}
        if(direction && view==="pixelCrop" && selected<4){const key=["x","y","width","height"][selected],n=cropDraft[key]+direction,min=selected<2?0:1;if(n<min || n>16384){message="Crop values must stay within image bounds.";return}cropDraft=Object.assign({},cropDraft,{[key]:n});return}
        if(command===inputManager.navigateDown || command===inputManager.navigateRight)selected=Math.min(labels().length-1,selected+1)
        else if(command===inputManager.navigateUp || command===inputManager.navigateLeft)selected=Math.max(0,selected-1)
    }
    function contrast(){
        if(!page)return ""
        function rgb(value){return Qt.darker(value,1)}
        function luminance(c){function linear(v){return v<=.04045?v/12.92:Math.pow((v+.055)/1.055,2.4)}return .2126*linear(c.r)+.7152*linear(c.g)+.0722*linear(c.b)}
        const palette=editorMode?appearance:page.appearance
        const item=current || {},style=item.presentation || {},component=!pageMode && !editorMode && !!current
        const inkKey=activeField.key==="bodyColor"?"bodyColor":activeField.key==="headingColor"?"headingColor":"labelColor"
        const ink=rgb(component?effective(item,{scope:"presentation",key:inkKey,fallback:palette.textColor}):palette.textColor)
        const surfaces=editorMode?[palette.surfaceColor,palette.selectedColor]:component?[effective(item,{scope:"presentation",key:"surfaceColor",fallback:palette.surfaceColor}),(style.fillMode==="gradient"?style.fillEndColor:undefined) || effective(item,{scope:"presentation",key:"surfaceColor",fallback:palette.surfaceColor})]:[palette.backgroundStart,palette.backgroundEnd]
        const opacity=component?effective(item,{scope:"presentation",key:"surfaceOpacity",fallback:1}):1
        const backgrounds=[palette.backgroundStart || palette.surfaceColor,palette.backgroundEnd || palette.surfaceColor]
        const ratios=[]
        for(const surface of surfaces)for(const background of backgrounds){const fg=rgb(surface),bg=rgb(background),blend=Qt.rgba(fg.r*opacity+bg.r*(1-opacity),fg.g*opacity+bg.g*(1-opacity),fg.b*opacity+bg.b*(1-opacity),1),a=luminance(ink),b=luminance(blend);ratios.push((Math.max(a,b)+.05)/(Math.min(a,b)+.05))}
        const ratio=Math.min(...ratios)
        return (ratio>=4.5?"Text contrast ":"Low text contrast · ")+ratio.toFixed(1)+":1 · surface estimate"
    }
    Loader {
        id:colorLoader;anchors.fill:parent;active:false;visible:root.view==="colorWheel";z:10
        sourceComponent:Component { StudioColorPicker {
        appearance:Object.keys(root.pickerAppearance).length?root.pickerAppearance:root.appearance;settings:root.options.colorPicker || ({})
        resetLabel:root.activeField.scope==="themeGroup"?"Use default color":root.view==="colorWheel" && root.fieldReturnView==="themeRoles"?"Use theme color":"Reset to theme";roleName:root.activeField.label || "Color";selectionRect:root.pageMode?null:root.selectionRect
        themeColors:root.pickerThemeColors;recentColors:root.recentColors.map((value,index)=>({name:"Recent "+(index+1),value:value}));mixedOriginal:root.pickerMixed
        contrastText:root.contrast()
        onPreview:(value,reset)=>{
            if(root.set(root.activeField,value,reset) && reset)Qt.callLater(()=>{
                if(root.view!=="colorWheel" || !root.session.proposalModel)return
                const model=root.pageId?root.session.proposalModel.pageModel(root.pageId):root.session.proposalModel
                colorPicker.sample=root.pageMode && root.activeField.scope==="themeGroup"?((model.appearance.colorTheme || {}).colors || {})[root.activeField.key]:root.pageMode && root.activeField.scope==="theme"?model.appearance[root.activeField.key]:root.effective(root.current,root.activeField)
            })
        }
        onAccepted:(value,reset)=>root.acceptColor(value,reset)
        onCanceled:root.cancelColor()
        onExactRequested:value=>root.beginKeyboard("color",value)
        } }
    }
    Image {id:assetProbe;visible:false;source:root.pageMode && root.page?root.page.wallpaperSource:root.current?root.current.logoSource || "":""}
    Loader {
        anchors.fill:parent;active:root.scalarTransactionActive;visible:root.view==="scalar";z:10
        sourceComponent:Component { Item { Rectangle {
            objectName:"studioScalarPanel"
            readonly property real uiScale:Math.min(root.width/1280,root.height/720)
            width:Math.min(root.width-32*uiScale,500*uiScale);height:scalarBody.implicitHeight+36*uiScale
            x:root.roomLeft?root.selectionRect.x-width-24*uiScale:root.roomRight?root.selectionRect.x+root.selectionRect.width+24*uiScale:root.width-width-24*uiScale
            y:Math.max(16*uiScale,(root.height-height)/2)
            color:root.scalarAppearance.surfaceColor;radius:16*uiScale;border.width:2;border.color:root.scalarAppearance.focusColor
            Column {
                id:scalarBody;x:18*parent.uiScale;y:18*parent.uiScale;width:parent.width-36*parent.uiScale;spacing:14*parent.uiScale
                Text {width:parent.width;text:root.activeField.label;elide:Text.ElideRight;color:root.scalarAppearance.textColor;font.pixelSize:24*root.scalarUnit;font.bold:true}
                Text {text:"Before "+root.scalarText(root.scalarOriginal)+"   →   "+(root.scalarResetChoice?"Theme · ":"")+root.scalarText(root.scalarDraft);color:root.scalarAppearance.textColor;font.pixelSize:22*root.scalarUnit}
                Slider {
                    id:scalarSlider;objectName:"studioScalarSlider";width:parent.width;height:38*root.scalarUnit
                    visible:root.activeField.control!=="stepper"
                    from:root.activeField.min || 0;to:root.activeField.max || 1;stepSize:root.activeField.step || 1;snapMode:Slider.SnapAlways;value:root.scalarDraft
                    Accessible.name:root.activeField.label
                    onMoved:{root.scalarControl=0;root.changeScalar(Number(value.toFixed(4)),false)}
                    background:Rectangle {x:scalarSlider.leftPadding;y:(scalarSlider.height-height)/2;width:scalarSlider.availableWidth;height:6*root.scalarUnit;radius:height/2;color:root.scalarAppearance.mutedColor;Rectangle {width:parent.width*scalarSlider.visualPosition;height:parent.height;radius:parent.radius;color:root.scalarAppearance.focusColor}}
                    handle:Rectangle {x:scalarSlider.leftPadding+scalarSlider.visualPosition*(scalarSlider.availableWidth-width);y:(scalarSlider.height-height)/2;width:22*root.scalarUnit;height:width;radius:width/2;color:root.scalarAppearance.focusColor;border.width:root.scalarControl===0?3:1;border.color:root.scalarAppearance.textColor}
                }
                Row {
                    objectName:"studioScalarStepper";visible:root.activeField.control==="stepper";width:parent.width;spacing:8*root.scalarUnit
                    Repeater {model:3;delegate:Rectangle {
                        required property int index
                        objectName:"studioScalarStep-"+index;width:(scalarBody.width-16*root.scalarUnit)/3;height:44*root.scalarUnit
                        readonly property bool available:index===1 || (index===0?root.scalarDraft>root.activeField.min:root.scalarDraft<root.activeField.max)
                        radius:7*root.scalarUnit;color:root.scalarAppearance.selectedColor;opacity:available?1:.45
                        border.width:root.scalarControl===0?2:0;border.color:root.scalarAppearance.focusColor
                        Text {anchors.centerIn:parent;text:parent.index===0?"−":parent.index===2?"+":root.scalarText(root.scalarDraft);color:root.scalarAppearance.textColor;font.pixelSize:22*root.scalarUnit}
                        Accessible.role:index===1?Accessible.StaticText:Accessible.Button
                        Accessible.name:(index===0?"Decrease ":index===2?"Increase ":"")+root.activeField.label+(index===1?" "+root.scalarText(root.scalarDraft):"")
                        MouseArea {anchors.fill:parent;enabled:parent.index!==1 && parent.available;onClicked:{root.scalarControl=0;root.changeScalar(root.scalarDraft+(parent.index===0?-1:1)*root.activeField.step,false)}}
                    }}
                }
                Row {
                    width:parent.width
                    Text {width:parent.width/2;text:root.scalarText(root.activeField.min || 0);color:root.scalarAppearance.mutedColor;font.pixelSize:15*root.scalarUnit}
                    Text {width:parent.width/2;horizontalAlignment:Text.AlignRight;text:root.scalarText(root.activeField.max || 1);color:root.scalarAppearance.mutedColor;font.pixelSize:15*root.scalarUnit}
                }
                Row {
                    visible:!!root.activeField.presets;spacing:8*root.scalarUnit
                    Repeater {
                        model:root.activeField.presets || []
                        delegate:Button {
                            required property var modelData;required property int index
                            width:(scalarBody.width-16*root.scalarUnit)/3;height:44*root.scalarUnit;text:modelData.name
                            onClicked:{root.scalarControl=1;root.scalarPreset=index;root.changeScalar(modelData.value,false)}
                            background:Rectangle {radius:Math.min(14*root.scalarUnit,parent.modelData.value*root.scalarUnit/4);color:root.scalarAppearance.selectedColor;border.width:root.scalarControl===1 && root.scalarPreset===parent.index?3:root.scalarDraft===parent.modelData.value?2:1;border.color:root.scalarAppearance.focusColor}
                            contentItem:Text {text:parent.text;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;color:root.scalarAppearance.textColor;font.pixelSize:16*root.scalarUnit}
                        }
                    }
                }
                Text {visible:!!root.message;width:parent.width;text:root.message;wrapMode:Text.Wrap;color:root.scalarAppearance.textColor;font.pixelSize:16*root.scalarUnit}
                Row {
                    spacing:8*root.scalarUnit
                    Repeater {
                        model:["Reset to theme","Done","Cancel"]
                        delegate:Button {
                            required property string modelData;required property int index
                            objectName:"studioScalarAction-"+index;width:(scalarBody.width-16*root.scalarUnit)/3;height:44*root.scalarUnit;text:modelData
                            onClicked:{root.scalarControl=index+root.scalarActionBase;root.scalarCommand(inputManager.confirm)}
                            background:Rectangle {radius:7*root.scalarUnit;color:root.scalarAppearance.selectedColor;border.width:root.scalarControl===parent.index+root.scalarActionBase?2:0;border.color:root.scalarAppearance.focusColor}
                            contentItem:Text {text:parent.text;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;color:root.scalarAppearance.textColor;font.pixelSize:15*root.scalarUnit}
                        }
                    }
                }
                Button {
                    objectName:"studioScalarExact";width:parent.width;height:36*root.scalarUnit;text:"Exact value…"
                    onClicked:{root.scalarControl=root.scalarActionBase+3;root.scalarCommand(inputManager.confirm)}
                    background:Rectangle {color:"transparent";radius:5*root.scalarUnit;border.width:root.scalarControl===root.scalarActionBase+3?2:0;border.color:root.scalarAppearance.focusColor}
                    contentItem:Text {text:parent.text;color:root.scalarAppearance.textColor;font.pixelSize:16*root.scalarUnit;verticalAlignment:Text.AlignVCenter}
                }
            }
        } } }
    }
    Rectangle {
        visible:root.collapsed && !root.previewActive && root.view!=="apps" && root.view!=="historyApps" && root.view!=="actionPicker";anchors.right:parent.right;anchors.bottom:parent.bottom;anchors.margins:24*root.unit
        width:Math.min(parent.width-48,440*root.unit);height:64*root.unit;radius:12*root.unit;color:root.appearance.surfaceColor;border.width:2;border.color:root.appearance.focusColor
        Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";anchors.fill:parent;anchors.margins:12*root.unit;text:"Show controls · selection stays full size";color:root.appearance.textColor;font.pixelSize:19*root.unit;wrapMode:Text.Wrap}
        MouseArea {anchors.fill:parent;onClicked:{root.controlsShown=true;root.hiddenControls=false}}
    }
    Rectangle {
        id:panel;visible:!root.collapsed && root.view!=="actionPicker" && root.view!=="apps" && root.view!=="historyApps" && root.view!=="framing" && root.view!=="imageBrowser" && root.view!=="keyboard" && root.view!=="colorWheel" && root.view!=="scalar" && root.view!=="slotInspector";width:root.panelWidth;height:root.panelHeight
        x:root.roomRight?root.selectionRect.x+root.selectionRect.width+24*root.unit:root.roomLeft?root.selectionRect.x-width-24*root.unit:(parent.width-width)/2
        y:Math.max(24*root.unit,Math.min(parent.height-height-24*root.unit,root.selectionRect?root.selectionRect.y:(parent.height-height)/2))
        radius:18*root.unit;color:root.appearance.surfaceColor;border.width:2;border.color:root.appearance.focusColor
        Column {
            anchors.fill:parent;anchors.margins:22*root.unit;spacing:10*root.unit
            Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";id:titleText;width:parent.width;text:root.pageMode?"Page appearance":root.targets.length>1?root.targets.length+" selected components":root.current?root.current.name || "Component":"Component";color:root.appearance.textColor;font.pixelSize:26*root.unit;elide:Text.ElideRight}
            Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";id:detailText;width:parent.width;text:root.view==="theme"?"Five shared colors":root.view==="themeRoles"?root.themeGroup.label+" colors":root.view==="simple"?"Choose what to change":root.view==="schemes"?"Choose a color scheme":root.view==="stylePresets"?"Choose a style":root.view==="fields"?(root.tabs[root.tab]==="Shell"?"Interface appearance":root.tabs[root.tab])+" · "+root.contrast():root.view==="tabs"?"Advanced settings":"Choose an option";color:root.appearance.mutedColor;font.pixelSize:17*root.unit;wrapMode:Text.Wrap}
            Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";id:statusText;width:parent.width;text:root.view==="playlistSource"?(root.playlistClient?root.playlistClient.status:"Kodi unavailable · Back returns without changes"):root.current && root.current.unavailableReason?root.current.unavailableReason+" · Change its source or On select link.":root.message;color:root.appearance.mutedColor;font.pixelSize:16*root.unit;wrapMode:Text.Wrap;maximumLineCount:3;elide:Text.ElideRight}
            Rectangle {
                id:shellPreviewCard;objectName:"studioShellThemePreview"
                visible:root.pageMode && root.tabs[root.tab]==="Shell"
                width:parent.width;height:68*root.unit;radius:sample.radius;color:sample.surface
                SurfacePalette {id:sample;appearance:root.shellPreview}
                Row {anchors.fill:parent;anchors.margins:8*root.unit;spacing:10*root.unit
                    Text {text:"Private preview";color:sample.text;font.pixelSize:16*root.unit}
                    Rectangle {width:80*root.unit;height:40*root.unit;color:sample.selected;border.width:2;border.color:sample.selectedFocus;radius:sample.radius
                        Text {anchors.centerIn:parent;text:"Selected";color:sample.selectedText;font.pixelSize:14*root.unit}}
                    Rectangle {width:65*root.unit;height:40*root.unit;color:sample.input;radius:sample.radius
                        Text {anchors.centerIn:parent;text:"Input";color:sample.inputText;font.pixelSize:14*root.unit}}
                    Text {text:"Error";color:sample.error;font.pixelSize:14*root.unit}
                }
            }
            Row {
                visible:root.view==="choices" && root.choices.length>0 && root.choices.length<=3;width:parent.width;spacing:8*root.unit
                Repeater {
                    model:root.view==="choices" && root.choices.length<=3?root.choices:[]
                    delegate:Button {
                        required property var modelData;required property int index
                        width:(panel.width-64*root.unit)/Math.max(1,root.choices.length);height:64*root.unit
                        text:modelData.name;Accessible.name:text
                        background:Rectangle {radius:8*root.unit;color:root.selected===index?root.appearance.selectedColor:root.appearance.surfaceColor;border.width:root.selected===index?3:1;border.color:root.appearance.focusColor}
                        contentItem:Text {text:parent.text;color:root.appearance.textColor;horizontalAlignment:Text.AlignHCenter;verticalAlignment:Text.AlignVCenter;wrapMode:Text.Wrap;font.pixelSize:18*root.unit}
                        onClicked:{root.selected=index;root.simpleSwatch=false;root.activate()}
                    }
                }
            }
            ListView {
                visible:root.view!=="choices" || root.choices.length>3
                id:list;objectName:"studioInspectorFields";width:parent.width;height:Math.max(48*root.unit,parent.height-titleText.height-detailText.height-statusText.height-footerText.height-4*parent.spacing-(shellPreviewCard.visible?shellPreviewCard.height+parent.spacing:0));clip:true;spacing:5*root.unit;currentIndex:root.selected;highlightRangeMode:ListView.ApplyRange;highlightMoveDuration:0
                model:root.labels()
                // A model reset can reset ListView currentIndex to zero; restore the remote field origin.
                onModelChanged:Qt.callLater(()=>{list.currentIndex=Qt.binding(()=>root.selected);list.positionViewAtIndex(root.selected,ListView.Contain)})
                delegate:Rectangle {
                    required property int index;required property string modelData
                    readonly property var rowField:root.view==="theme" && index<root.themeGroups.length?root.groupField(root.themeGroups[index]):root.view==="themeRoles" && index<root.themeGroup.roles.length?{scope:"theme",key:root.themeGroup.roles[index].key,type:"color"}:root.view==="fields" && root.tabs[root.tab]!=="More"?root.fields[index]:null
                    width:list.width;height:Math.max(48*root.unit,fieldLabel.implicitHeight+20*root.unit,scrollCheckbox.visible?scrollCheckbox.contentItem.implicitHeight+20*root.unit:0,propertySwitch.visible?propertySwitch.contentItem.implicitHeight+20*root.unit:0);radius:8*root.unit;color:index===root.selected?root.appearance.selectedColor:"transparent";border.width:index===root.selected?2:0;border.color:root.appearance.focusColor
                    Text {id:fieldLabel;visible:!scrollCheckbox.visible && !propertySwitch.visible;textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";anchors.fill:parent;anchors.margins:10*root.unit;anchors.rightMargin:colorSample.visible?48*root.unit:10*root.unit;text:modelData;color:root.appearance.textColor;font.pixelSize:18*root.unit;wrapMode:Text.Wrap}
                    Rectangle {id:colorSample;objectName:root.view==="theme"?"studioThemeSwatch-"+index:"studioRoleSwatch-"+index;visible:!!parent.rowField && parent.rowField.type==="color";anchors.right:parent.right;anchors.rightMargin:12*root.unit;anchors.verticalCenter:parent.verticalCenter;width:26*root.unit;height:width;radius:5*root.unit;color:visible?root.effective(root.current,parent.rowField):"transparent";border.width:root.view==="theme" && root.simpleSwatch && root.selected===index?3:1;border.color:root.appearance.focusColor;z:3
                        Accessible.role:Accessible.Button;Accessible.name:parent.rowField?"Change "+(parent.rowField.label || parent.rowField.key)+" color":""
                        MouseArea {anchors.fill:parent;onClicked:{root.selected=index;if(root.view==="theme"){root.simpleSwatch=true;root.activate()}else{root.fieldReturnView=root.view;root.activateField(parent.parent.rowField)}}}
                    }
                    CheckBox {
                        id:scrollCheckbox;objectName:"studioScrollingCheckbox";anchors.fill:parent;visible:!!parent.rowField && parent.rowField.type==="scrolling"
                        checkable:false;checked:visible && root.effective(root.current,parent.rowField)===true
                        text:visible?parent.rowField.label:"";font.pixelSize:18*root.unit
                        indicator:Rectangle {x:8*root.unit;anchors.verticalCenter:parent.verticalCenter;width:24*root.unit;height:width;radius:4*root.unit;color:scrollCheckbox.checked?root.appearance.focusColor:root.appearance.surfaceColor;border.width:2;border.color:root.appearance.focusColor;Text {anchors.centerIn:parent;text:scrollCheckbox.checked?"✓":"";color:root.appearance.surfaceColor}}
                        contentItem:Text {text:scrollCheckbox.text;leftPadding:44*root.unit;verticalAlignment:Text.AlignVCenter;color:root.appearance.textColor;font:scrollCheckbox.font;wrapMode:Text.Wrap}
                        onClicked:{root.selected=index;root.activateField(parent.rowField)}
                    }
                    Switch {
                        id:propertySwitch
                        objectName:"studioSwitch-"+(parent.rowField?parent.rowField.key:"")
                        anchors.fill:parent;visible:!!parent.rowField && parent.rowField.type==="toggle"
                        checkable:true;checked:visible && root.effective(root.current,parent.rowField)===true
                        text:visible?parent.rowField.label:"";Accessible.name:text;Accessible.checkable:true;Accessible.checked:checked
                        indicator:Rectangle {
                            x:propertySwitch.width-width-12*root.unit;anchors.verticalCenter:parent.verticalCenter
                            width:48*root.unit;height:26*root.unit;radius:height/2
                            color:propertySwitch.checked?root.appearance.focusColor:root.appearance.surfaceColor
                            border.width:1;border.color:root.appearance.mutedColor
                            Rectangle {width:18*root.unit;height:width;radius:width/2;y:4*root.unit;x:(propertySwitch.checked?26:4)*root.unit;color:propertySwitch.checked?root.appearance.surfaceColor:root.appearance.textColor}
                        }
                        contentItem:Text {text:propertySwitch.text;leftPadding:10*root.unit;rightPadding:72*root.unit;verticalAlignment:Text.AlignVCenter;color:root.appearance.textColor;font.pixelSize:18*root.unit;font.family:root.appearance.fontFamily || "DejaVu Sans";wrapMode:Text.Wrap}
                        onClicked:{root.selected=index;root.activateField(parent.rowField);checked=Qt.binding(()=>propertySwitch.visible && root.effective(root.current,propertySwitch.parent.rowField)===true)}
                    }
                    Accessible.role:Accessible.Button;Accessible.name:modelData;Accessible.ignored:scrollCheckbox.visible || propertySwitch.visible
                    MouseArea {anchors.fill:parent;enabled:!scrollCheckbox.visible && !propertySwitch.visible;onClicked:{root.selected=index;root.simpleSwatch=false;root.activate()}}
                }
            }
            Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";id:footerText;width:parent.width;text:root.view==="buttonList"?qsTr("Confirm shows or hides · Left/Right reorders · Back cancels"):root.collapseNeeded?"Confirm edits · Back returns":"Adjust · Menu resets · Back returns";color:root.appearance.mutedColor;font.pixelSize:14*root.unit;wrapMode:Text.Wrap}
        }
        Rectangle {visible:true;anchors.right:parent.right;anchors.top:parent.top;width:140*root.unit;height:34*root.unit;color:root.appearance.selectedColor;Text {textFormat:Text.PlainText;font.family:root.appearance.fontFamily || "DejaVu Sans";anchors.centerIn:parent;text:"Hide controls";color:root.appearance.textColor;font.pixelSize:14*root.unit}MouseArea {anchors.fill:parent;onClicked:root.hiddenControls=true}}

    }
    Loader {
        id:actionLoader;anchors.fill:parent;visible:root.view==="actionPicker";active:root.visible && root.activeField.type==="action" && ["actionPicker","mediaAction","keyboard"].indexOf(root.view)>=0
        sourceComponent:Component {StudioActionPicker {
            anchors.fill:parent;actions:[{name:"None · clear link",action:{}}].concat(root.actions,[{name:"Play a Kodi movie…",needsMedia:"movies"},{name:"Open a Kodi show…",needsMedia:"shows"}]);appearance:root.appearance;categories:root.options.actionCategories || []
            intents:(root.simpleSettings.actionIntents || []).concat(root.localOverlays.map(item=>({name:qsTr("Open %1").arg(item.name),action:{type:"open-overlay",panelId:item.id}})),root.localPanels.length && root.panelPages.length
                ? [{name:qsTr("Show page in panel"),localPanel:true}] : [])
            onCanceled:{root.view=root.fieldReturnView;root.selected=root.returnSelection}
            onPicked:entry=>root.chooseAction(entry)
        }}
    }
    Loader {
        id:framingLoader;anchors.fill:parent;active:root.view==="framing";z:12
        sourceComponent:StudioImageFraming {
            appearance:root.appearance;source:assetProbe.source;componentItem:root.pageMode?null:root.current;componentAppearance:root.page?root.page.appearance:root.appearance;targetGeometry:root.framingGeometry;artworkResolver:root.session.model
            original:root.pageMode?root.page.composition.background || {}:root.current.presentation || {}
            onPreviewed:value=>root.framingPreview(value)
            onAccepted:root.acceptFraming()
            onCanceled:root.cancelFraming()
        }
    }
    Loader {
        id:artworkBrowser;anchors.fill:parent;active:root.view==="imageBrowser";z:12
        sourceComponent:StudioArtworkPicker {
            session:root.session;appearance:root.appearance;stillOnly:root.pageMode
            onPicked:source=>root.pickArtwork(source)
            onCanceled:{root.view="artwork";root.selected=0}
            onAdvancedPath:root.beginKeyboard("import","")
        }
    }
    StudioMediaPicker {id:media;collections:root.actions.filter(a=>a.action && a.action.type==="open-collection");anchors.fill:parent;visible:root.view==="mediaAction";provider:root.provider;appearance:root.appearance;onCanceled:root.view=root.activeField.key==="fixedMedia"?root.fieldReturnView:"actionPicker";onPicked:action=>root.saveMediaChoice(action)}
    Loader {
        id:appPickerLoader;anchors.fill:parent;active:root.visible && (root.view==="apps" || root.view==="historyApps")
        onLoaded:item.begin(root.appSelection,root.view==="historyApps"?"selected":root.current && root.current.appCollection?root.current.appCollection.mode || "selected":"selected")
        sourceComponent:Component {StudioAppPicker {
            anchors.fill:parent;apps:root.apps;settings:root.options.appPicker || ({});appearance:root.appearance
            selectionLimit:root.view==="historyApps"?50:128
            heading:root.view==="historyApps"?"App opening sources":""
            description:root.view==="historyApps"?"Openings after opt-in, this session only. Service viewing history is unavailable; no accounts or browser history are read. Clear keeps local media only.":""
            onCanceled:{root.view=root.fieldReturnView;root.selected=root.returnSelection}
            onAccepted:(mode,ids)=>{const chosen=root.view==="historyApps" && mode==="all"?root.apps.map(a=>a.action.appId):ids;const success=root.view==="historyApps"?root.set(root.activeField,chosen,false):root.run("setApps",{id:root.current.id,mode:mode,apps:chosen});if(success){root.appSelection=chosen.slice();root.view=root.fieldReturnView;root.selected=root.returnSelection}else message=root.message}
        }}
    }
    OnScreenKeyboard {
        id:keyboard;objectName:"inspectorKeyboard";anchors.fill:parent;visible:root.view==="keyboard";appearance:root.appearance;hint:root.message
        onCanceled:{root.view=root.returnView;root.selected=root.keyboardSelection;if(root.keyboardKind==="scalarNumber")root.message=""}
        onAccepted:text=>{
            if(root.keyboardKind==="scalarNumber"){
                const value=Number(text)/(root.activeField.displayScale || 1)
                if(!text.trim() || !Number.isFinite(value) || value<root.activeField.min || value>root.activeField.max || root.activeField.step>=1 && !Number.isInteger(value)){root.message="Choose a value within the slider range.";return}
                root.view="scalar";root.changeScalar(value,false);return
            }
            if(root.keyboardKind==="color"){
                if(!/^#[0-9a-fA-F]{6}$/.test(text)){root.message="Use # followed by six hexadecimal digits.";return}
                root.view="colorWheel";colorPicker.choose(text);return
            }
            if(root.keyboardKind==="import"){root.pickArtwork(text);return}
            if(root.keyboardKind.startsWith("library:")){
                if(!text.trim()){root.message=qsTr("Enter a value, or press Back to keep the current source.");return}
                root.applyLibrarySource(root.keyboardKind.slice(8),text.trim());return
            }
            if(root.keyboardKind==="pixel"){const n=Number(text),key=["x","y","width","height"][root.keyboardSelection];if(!Number.isInteger(n) || n<(root.keyboardSelection<2?0:1) || n>16384){root.message="Enter a whole pixel value within the image bounds.";return}root.cropDraft=Object.assign({},root.cropDraft,{[key]:n});root.view="pixelCrop";root.selected=root.keyboardSelection;return}
            let f=root.activeField,value=text
            if(root.keyboardKind==="number" || root.keyboardKind==="cropNumber"){
                if(root.keyboardKind==="cropNumber")f=root.cropField(root.keyboardSelection)
                value=Number(text);if(!text.trim() || !Number.isFinite(value) || value<f.min || value>f.max || f.step>=1 && !Number.isInteger(value)){root.message="Enter "+f.min+"–"+f.max+" for "+f.label+".";return}
            }
            if(root.keyboardKind==="target")value=Object.assign({},root.pendingAction,{target:text})
            if(root.set(f,value,false)){
                root.view=root.keyboardKind==="cropNumber"?"crop":root.returnView==="headerFields"?"headerFields":"fields"
                root.selected=root.keyboardKind==="cropNumber"?root.keyboardSelection:root.returnSelection
            }
        }
    }
    Loader {
        id:sourcePolicyEditor;anchors.fill:parent;active:root.view==="sourcePolicy"
        sourceComponent:SourceSettingsView {
            appearance:root.appearance;layoutModel:root.session?root.session.model:null;manager:null;policyOnly:true
            Component.onCompleted:{draft=Object.assign({},root.options.sourcePolicyDefaults || {},(root.rawPage.theme || {}).sourcePolicy || {});view="policy";selectedIndex=0}
            onPolicyAccepted:policy=>{if(root.run("pagePatch",{scope:"theme",value:{sourcePolicy:policy}})){root.view=root.fieldReturnView;root.selected=root.returnSelection}}
            onPolicyCancelled:{root.view=root.fieldReturnView;root.selected=root.returnSelection}
        }
    }
    StudioSlotInspector {id:slotInspector;anchors.fill:parent;visible:root.view==="slotInspector";session:root.session;page:root.page;pageId:root.pageId;options:root.options;appearance:root.appearance;selectedIds:root.selectedIds
        // Restore the exact opener whether Slots was selected from simple or advanced controls.
        onClosed:{root.view=root.detailsOpen?"tabs":"simple";root.selected=root.detailsOpen?root.tab:6}
        onOperation:name=>root.operation(name)
    }
}
