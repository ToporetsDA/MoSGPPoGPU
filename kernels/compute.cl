
// ============================================================
// Comparison
// ============================================================

__kernel void less_i32(
    __global const int* a,
    const uint aIsScalar,
    __global const int* b,
    const uint bIsScalar,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const int av = a[aIsScalar ? 0 : i];
    const int bv = b[bIsScalar ? 0 : i];

    output[i] = (uchar)(av < bv);
}

__kernel void less_i64(
    __global const long* a,
    const uint aIsScalar,
    __global const long* b,
    const uint bIsScalar,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const long av = a[aIsScalar ? 0 : i];
    const long bv = b[bIsScalar ? 0 : i];

    output[i] = (uchar)(av < bv);
}

__kernel void less_f32(
    __global const float* a,
    const uint aIsScalar,
    __global const float* b,
    const uint bIsScalar,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = a[aIsScalar ? 0 : i];
    const float bv = b[bIsScalar ? 0 : i];

    output[i] = (uchar)(av < bv);
}

__kernel void bigger_f32(
    __global const float* a,
    const uint aIsScalar,
    __global const float* b,
    const uint bIsScalar,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = a[aIsScalar ? 0 : i];
    const float bv = b[bIsScalar ? 0 : i];

    output[i] = (uchar)(av > bv);
}

__kernel void max_i32(
    __global const int* a,
    const uint aIsScalar,
    __global const int* b,
    const uint bIsScalar,
    __global int* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const int av = a[aIsScalar ? 0 : i];
    const int bv = b[bIsScalar ? 0 : i];

    output[i] = max(av, bv);
}

// ============================================================
// Arithmetic
// ============================================================

__kernel void add_i32_f32(
    __global const int* a,
    const uint aIsScalar,
    __global const float* b,
    const uint bIsScalar,
    __global float* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = convert_float(a[aIsScalar ? 0 : i]);
    const float bv = b[bIsScalar ? 0 : i];

    output[i] = av + bv;
}

__kernel void subtract_i32(
    __global const int* a,
    const uint aIsScalar,
    __global const int* b,
    const uint bIsScalar,
    __global int* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const int av = a[aIsScalar ? 0 : i];
    const int bv = b[bIsScalar ? 0 : i];

    output[i] = av - bv;
}

__kernel void subtract_i64(
    __global const long* a,
    const uint aIsScalar,
    __global const long* b,
    const uint bIsScalar,
    __global long* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const long av = a[aIsScalar ? 0 : i];
    const long bv = b[bIsScalar ? 0 : i];

    output[i] = av - bv;
}

__kernel void subtract_f32(
    __global const float* a,
    const uint aIsScalar,
    __global const float* b,
    const uint bIsScalar,
    __global float* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = a[aIsScalar ? 0 : i];
    const float bv = b[bIsScalar ? 0 : i];

    output[i] = av - bv;
}

__kernel void multiply_f32_i32(
    __global const float* a,
    const uint aIsScalar,
    __global const int* b,
    const uint bIsScalar,
    __global float* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = a[aIsScalar ? 0 : i];
    const float bv = convert_float(b[bIsScalar ? 0 : i]);

    output[i] = av * bv;
}

__kernel void divide_i32(
    __global const int* a,
    const uint aIsScalar,
    __global const int* b,
    const uint bIsScalar,
    __global float* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = convert_float(a[aIsScalar ? 0 : i]);
    const float bv = convert_float(b[bIsScalar ? 0 : i]);

    output[i] = av / bv;
}

__kernel void divide_i64_f32(
    __global const long* a,
    const uint aIsScalar,
    __global const float* b,
    const uint bIsScalar,
    __global float* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const float av = convert_float(a[aIsScalar ? 0 : i]);
    const float bv = b[bIsScalar ? 0 : i];

    output[i] = av / bv;
}

__kernel void ceil_f32(
    __global const float* input,
    const uint inputIsScalar,
    __global float* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    output[i] = ceil(input[inputIsScalar ? 0 : i]);
}

// ============================================================
// Logic
// Boolean values are stored as uint8: 0 or 1.
// ============================================================

__kernel void invert_bool(
    __global const uchar* input,
    const uint inputIsScalar,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    output[i] = (uchar)(input[inputIsScalar ? 0 : i] == 0);
}

__kernel void and_bool(
    __global const uchar* a,
    const uint aIsScalar,
    __global const uchar* b,
    const uint bIsScalar,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const uchar av = a[aIsScalar ? 0 : i];
    const uchar bv = b[bIsScalar ? 0 : i];

    output[i] = (uchar)(av != 0 && bv != 0);
}

// ============================================================
// Specialized: has
//
// Inputs:
//   candidateWeekdays       [candidateCount]
//   selectedWeekdays        [selectedWeekdaysCount]
//   selectedWeekdayOffsets  [offsetsCount]
//   candidateOwners         [candidateCount]
//
// For each candidate:
//   owner = candidateOwners[i]
//   search candidateWeekdays[i] in
//   selectedWeekdays[offsets[owner] ... offsets[owner + 1])
//
// Output:
//   Boolean array [candidateCount]
// ============================================================

__kernel void has_i32(
    __global const int* candidateWeekdays,
    __global const int* selectedWeekdays,
    __global const int* selectedWeekdayOffsets,
    __global const int* candidateOwners,
    __global uchar* output,
    const uint candidateCount,
    const uint selectedWeekdaysCount,
    const uint offsetsCount
) {
    const size_t i = get_global_id(0);

    if (i >= candidateCount) return;

    const int owner = candidateOwners[i];

    if (owner < 0 || (uint)(owner + 1) >= offsetsCount) {
        output[i] = 0;
        return;
    }

    const int start = selectedWeekdayOffsets[owner];
    const int end = selectedWeekdayOffsets[owner + 1];

    if (
        start < 0 ||
        end < start ||
        (uint)end > selectedWeekdaysCount
    ) {
        output[i] = 0;
        return;
    }

    const int weekday = candidateWeekdays[i];
    uchar found = 0;

    for (int j = start; j < end; ++j) {
        if (selectedWeekdays[j] == weekday) {
            found = 1;
            break;
        }
    }

    output[i] = found;
}

// ============================================================
// Specialized: ancestor_access
//
// Inputs:
//   ownAccess    Boolean matrix [nodeCount, userCount]
//   parentIndices Int32 array [nodeCount]
//   nodeCount    Int32 scalar
//   userCount    Int32 scalar
//
// One work-item processes one (node, user) pair.
// The result is true only when the user has access
// to the node and every ancestor up to the root.
//
// Output:
//   Boolean matrix [nodeCount, userCount]
// ============================================================

__kernel void ancestor_access(
    __global const uchar* ownAccess,
    __global const int* parentIndices,
    __global const int* nodeCountData,
    __global const int* userCountData,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const int nodeCount = nodeCountData[0];
    const int userCount = userCountData[0];

    if (nodeCount <= 0 || userCount <= 0) {
        output[i] = 0;
        return;
    }

    const size_t expectedCount =
        (size_t)nodeCount * (size_t)userCount;

    if (i >= expectedCount) {
        output[i] = 0;
        return;
    }

    const int userIndex = (int)(i % (size_t)userCount);
    int currentNode = (int)(i / (size_t)userCount);

    uchar accessible = 1;
    int depth = 0;

    while (currentNode >= 0) {

        // Захист від некоректного індексу або циклу в parentIndices.
        if (currentNode >= nodeCount || depth >= nodeCount) {
            accessible = 0;
            break;
        }

        const size_t accessIndex =
            (size_t)currentNode * (size_t)userCount +
            (size_t)userIndex;

        if (ownAccess[accessIndex] == 0) {
            accessible = 0;
            break;
        }

        const int parent = parentIndices[currentNode];

        if (parent < -1) {
            accessible = 0;
            break;
        }

        currentNode = parent;
        ++depth;
    }

    output[i] = accessible;
}

// ============================================================
// Specialized: activity_ancestor_access
//
// Inputs:
//   ownAccess          Int32 matrix [nodeCount, userCount]
//   parentIndices      Int32 array [nodeCount]
//   activityNodeIndices Int32 array [activityCount]
//   nodeCount          Int32 scalar
//   userCount          Int32 scalar
//
// One work-item processes one (activity, user) pair.
// It checks own access of the activity and all its ancestors.
//
// Output:
//   Boolean matrix [activityCount, userCount]
//
// ownAccess:
//   0  - access allowed
//  -1  - access denied
// ============================================================

__kernel void activity_ancestor_access(
    __global const int* ownAccess,
    __global const int* parentIndices,
    __global const int* activityNodeIndices,
    __global const int* nodeCountData,
    __global const int* userCountData,
    __global uchar* output,
    const uint count
) {
    const size_t i = get_global_id(0);

    if (i >= count) return;

    const int nodeCount = nodeCountData[0];
    const int userCount = userCountData[0];

    if (nodeCount <= 0 || userCount <= 0) {
        output[i] = 0;
        return;
    }

    const int activityIndex = (int)(i / (size_t)userCount);
    const int userIndex = (int)(i % (size_t)userCount);

    int currentNode = activityNodeIndices[activityIndex];

    // Індекс активності повинен вказувати на існуючий вузол.
    if (currentNode < 0 || currentNode >= nodeCount) {
        output[i] = 0;
        return;
    }

    uchar accessible = 1;
    int depth = 0;

    while (currentNode >= 0) {

        // Захист від некоректного індексу або циклу.
        if (currentNode >= nodeCount || depth >= nodeCount) {
            accessible = 0;
            break;
        }

        const size_t accessIndex =
            (size_t)currentNode * (size_t)userCount +
            (size_t)userIndex;

        if (ownAccess[accessIndex] < 0) {
            accessible = 0;
            break;
        }

        const int parent = parentIndices[currentNode];

        if (parent < -1) {
            accessible = 0;
            break;
        }

        currentNode = parent;
        ++depth;
    }

    output[i] = accessible;
}
