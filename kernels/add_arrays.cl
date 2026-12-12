
__kernel void add_arrays(
    __global const int* a,
    __global const int* b,
    __global int* result,
    const uint count
) {
    // Глобальний індекс поточного work-item.
    size_t i = get_global_id(0);

    // Один work-item обробляє один елемент.
    if (i < count) {
        result[i] = a[i] + b[i];
    }
}
