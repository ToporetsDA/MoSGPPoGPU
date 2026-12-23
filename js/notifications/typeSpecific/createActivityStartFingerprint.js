
const createActivityStartFingerprint = (
    object,
    nextStartTime
) => {

    const repeat = object.repeat ?? false

    let days = null

    if (repeat) {
        days = Array.isArray(object.days)
            ? [...new Set(object.days)].sort()
            : object.days
    }

    return JSON.stringify({
        startDate: object.startDate,
        endDate: object.endDate,
        startTime: object.isTimed ? object.startTime : null,
        isTimed: object.isTimed,
        repeat,
        days,
        nextStartTime
    })
}

module.exports = {
    createActivityStartFingerprint
}
