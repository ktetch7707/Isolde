.pragma library

// Translate physical commands once so surfaces can share the same directional rules.
function directionFor(command, input) {
    if (command === input.navigateLeft) return "left"
    if (command === input.navigateRight) return "right"
    if (command === input.navigateUp) return "up"
    if (command === input.navigateDown) return "down"
    return ""
}

// Reverse the last move only while both targets still exist in the current scope.
function reverseTarget(entries, current, direction, previous) {
    const opposite = {left:"right", right:"left", up:"down", down:"up"}
    if (!previous || current.id !== previous.to || direction !== opposite[previous.direction]) return null
    return entries.find(entry => entry.id === previous.from) || null
}

// Rank footprints by alignment, distance and center offset. Authored order breaks exact ties.
function spatialTarget(entries, current, direction) {
    const horizontal = direction === "left" || direction === "right"
    const forward = direction === "right" || direction === "down"
    const axis = horizontal ? "x" : "y"
    const length = horizontal ? "width" : "height"
    const cross = horizontal ? "y" : "x"
    const breadth = horizontal ? "height" : "width"
    const origin = current.placement
    const originIndex = entries.findIndex(entry => entry.id === current.id)
    const candidates = []
    for (let index = 0; index < entries.length; ++index) {
        const entry = entries[index]
        if (index === originIndex) continue
        const target = entry.placement
        const edgeDistance = forward ? target[axis] - (origin[axis] + origin[length])
                                     : origin[axis] - (target[axis] + target[length])
        const centerDelta = (target[axis] + target[length] / 2 - origin[axis] - origin[length] / 2)
                          * (forward ? 1 : -1)
        const overlap = Math.min(origin[cross] + origin[breadth], target[cross] + target[breadth])
                      - Math.max(origin[cross], target[cross])
        const offset = Math.abs(origin[cross] + origin[breadth] / 2 - target[cross] - target[breadth] / 2)
        // Overlapping authored targets can still be reached in center order.
        // For coincident centers, horizontal reading order gives each target a distinct stop.
        const coincident = horizontal && centerDelta === 0 && offset === 0
            && (forward ? index > originIndex : index < originIndex)
        if (edgeDistance < 0 && !(overlap > 0 && (centerDelta > 0 || coincident))) continue
        const distance = edgeDistance >= 0 ? edgeDistance : Math.abs(centerDelta)
        candidates.push({entry:entry, offAxis:overlap <= 0, gap:Math.max(0,-overlap), distance:distance,
                         offset:offset, ordinalDistance:Math.abs(index-originIndex)})
    }
    candidates.sort((a,b) => a.offAxis-b.offAxis || a.gap-b.gap || a.distance-b.distance
        || a.offset-b.offset || a.ordinalDistance-b.ordinalDistance)
    return candidates.length ? candidates[0].entry : null
}

// Flow sections use rows and column centers. Side-by-side sections share the same row band.
function flowTarget(entries, current, direction) {
    const horizontal = direction === "left" || direction === "right"
    const sign = direction === "right" || direction === "down" ? 1 : -1
    const candidates = entries.filter(entry => horizontal
        ? (entry.row === current.row || entry.sectionId !== current.sectionId
            && Math.floor(entry.row / 100) === Math.floor(current.row / 100)) && (entry.x-current.x)*sign > 0
        : (entry.row-current.row)*sign > 0)
    candidates.sort((a,b) => horizontal
        ? Math.abs(a.row-current.row)-Math.abs(b.row-current.row) || Math.abs(a.x-current.x)-Math.abs(b.x-current.x)
        : (a.row-b.row)*sign || Math.abs(a.x-current.x)-Math.abs(b.x-current.x))
    return candidates.length ? candidates[0] : null
}

// A scope supplies its current rendered targets and an optional reversible edge.
function target(entries, current, direction, previous, wrap) {
    const authored = current && current.focusTargets ? current.focusTargets[direction] : ""
    if (authored) {
        const exact = entries.find(entry => entry.id === authored)
        if (exact) return exact
    }
    return reverseTarget(entries, current, direction, previous)
        || (current.placement ? spatialTarget(entries, current, direction) : flowTarget(entries, current, direction))
        || (wrap && (direction === "left" || direction === "right") ? wrapTarget(entries, current, direction) : null)
}

// Wrap across the chosen axis, keeping the current horizontal lane when possible.
function wrapTarget(entries, current, direction) {
    const horizontal = direction === "left" || direction === "right"
    const sign = direction === "right" || direction === "down" ? 1 : -1
    const row = current ? (current.placement ? current.placement.y : current.row) : 0
    const x = current ? current.x : 0
    const candidates = entries.filter(entry => !current || entry.id !== current.id).map(entry => {
        const entryRow = entry.placement ? entry.placement.y : entry.row
        const edge = horizontal ? entry.x : entryRow
        return {entry:entry, edge:edge, lane:horizontal ? Math.abs(entryRow-row) : Math.abs(entry.x-x)}
    })
    candidates.sort((a,b) => horizontal ? a.lane-b.lane || (a.edge-b.edge)*sign
                                      : (a.edge-b.edge)*sign || a.lane-b.lane)
    return candidates.length ? candidates[0].entry : null
}

// Ordered controls stop at their edge. The owning surface decides whether a neighboring scope exists.
function step(index, count, delta) {
    if (count === 0) return -1
    const next = index + delta
    return next >= 0 && next < count ? next : -1
}

// Grid rows have hard horizontal edges, with a nearest-column fallback on a short last row.
function gridTarget(index, count, columns, direction) {
    if (index < 0 || index >= count) return -1
    const column = index % columns
    if (direction === "left") return column > 0 ? index - 1 : -1
    if (direction === "right") return column + 1 < columns ? step(index, count, 1) : -1
    if (direction === "up") return step(index, count, -columns)
    return index - column + columns < count ? Math.min(count - 1, index + columns) : -1
}
