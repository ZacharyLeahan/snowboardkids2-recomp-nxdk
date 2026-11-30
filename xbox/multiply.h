/* Full R4300 product on a 32-bit target, split into 32-bit limbs. */
static inline void DMULTU(uint64_t a, uint64_t b, uint64_t* lo, uint64_t* hi) {
    uint64_t a0 = (uint32_t) a, b0 = (uint32_t) b;
    uint64_t a1 = a >> 32, b1 = b >> 32;
    uint64_t low = a0 * b0;
    uint64_t cross = a1 * b0 + (low >> 32);
    uint64_t middle = (uint32_t) cross + a0 * b1;
    *lo = (middle << 32) | (uint32_t) low;
    *hi = a1 * b1 + (cross >> 32) + (middle >> 32);
}

static inline void DMULT(int64_t a, int64_t b, int64_t* lo, int64_t* hi) {
    uint64_t low, high;
    DMULTU(a, b, &low, &high);
    if (a < 0)
        high -= (uint64_t) b;
    if (b < 0)
        high -= (uint64_t) a;
    *lo = (int64_t) low;
    *hi = (int64_t) high;
}
