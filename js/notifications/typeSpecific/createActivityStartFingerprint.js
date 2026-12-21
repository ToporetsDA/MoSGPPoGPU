
const createActivityStartFingerprint = (
    activity,
    nextStartTime
) => {

    const repeat = activity.repeat ?? false

    let days = null

    if (repeat) {
        days = Array.isArray(activity.days)
            ? [...new Set(activity.days)].sort()
            : activity.days
    }

    return JSON.stringify({
        startDate: activity.startDate,
        endDate: activity.endDate,
        startTime: activity.isTimed ? activity.startTime : null,
        isTimed: activity.isTimed,
        repeat,
        days,
        nextStartTime
    })
}

module.exports = {
    createActivityStartFingerprint
}
