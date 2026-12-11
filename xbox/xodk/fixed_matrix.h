/* Specialized RSP matrix products. The caller supplies a separate result
 * matrix because the game can replace either operand with the product. */
#pragma once
#include <stdbool.h>
#include <stdint.h>

static inline int64_t xbox_matrix_term(int32_t a, int32_t b) {
    return ((int64_t)a * b) >> 16;
}

static inline int32_t xbox_matrix_clamp(int64_t value) {
    if (value > INT32_MAX) return INT32_MAX;
    if (value < INT32_MIN) return INT32_MIN;
    return (int32_t)value;
}

static bool xbox_affine_product(int32_t result[4][4], const int32_t a[4][4], const int32_t b[4][4]) {
    if (a[0][3] || a[1][3] || a[2][3] || a[3][3] != 65536) return false;

    /* In this projection, x and y each affect one output, while z can
     * contribute to both depth and w. Only the last row adds translation. */
    if (!(b[0][1] | b[0][2] | b[0][3] | b[1][0] | b[1][2] | b[1][3] | b[2][0] | b[2][1])) {
        for (unsigned i = 0; i < 4; ++i) {
            result[i][0] = xbox_matrix_clamp(xbox_matrix_term(a[i][0], b[0][0]) + (i == 3 ? b[3][0] : 0));
            result[i][1] = xbox_matrix_clamp(xbox_matrix_term(a[i][1], b[1][1]) + (i == 3 ? b[3][1] : 0));
            result[i][2] = xbox_matrix_clamp(xbox_matrix_term(a[i][2], b[2][2]) + (i == 3 ? b[3][2] : 0));
            result[i][3] = xbox_matrix_clamp(xbox_matrix_term(a[i][2], b[2][3]) + (i == 3 ? b[3][3] : 0));
        }
        return true;
    }
    if (b[0][3] || b[1][3] || b[2][3] || b[3][3] != 65536) return false;
    for (unsigned i = 0; i < 4; ++i) {
        for (unsigned j = 0; j < 3; ++j) {
            int64_t sum = xbox_matrix_term(a[i][0], b[0][j]) + xbox_matrix_term(a[i][1], b[1][j])
                        + xbox_matrix_term(a[i][2], b[2][j]);
            result[i][j] = xbox_matrix_clamp(sum + (i == 3 ? b[3][j] : 0));
        }
        result[i][3] = a[i][3];
    }
    return true;
}
