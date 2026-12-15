.pragma library

// Apply independent states first and then combinations, keeping focus visible through provider updates.
function resolve(base,tokens) {
    const states=base.states || {}
    const active=new Set(tokens.filter(Boolean).reduce((all,token)=>all.concat(String(token).split("+")),[]))
    const result=Object.assign({},base,states.normal || {})
    for(const token of active)if(token!=="normal")Object.assign(result,states[token] || {})
    for(const size of [2,3]){
        for(const key of Object.keys(states)){
            const parts=key.split("+")
            if(parts.length===size && parts.every(part=>active.has(part)))Object.assign(result,states[key])
        }
    }
    if(active.has("focused"))result.focusWidth=Math.max(2,result.focusWidth ?? 3)
    return result
}

// Preserve saved resume state independently of the current player's transient transport state.
function media(item) {
    if(!item)return []
    return [item.current || item.queueCurrent?"active":"",item.unavailable?"unavailable":"",
        item.playbackState || "",item.playcount>0 || item.watchState==="watched"?"completed":
        item.resume?.position>0?"in-progress":""].filter(Boolean)
}
