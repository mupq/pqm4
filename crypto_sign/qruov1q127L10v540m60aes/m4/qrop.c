#include "qrop.h"

void generate_Pi3(xgf *pi3, const xgf *sdt, const xgf *pi1, const xgf *pi2t)
{
    xgf row[QRUOV_V];
    for (int i = 0; i < QRUOV_M; i++) {
        for (int k = 0; k < QRUOV_V; k++)
            xgf_dot(&row[k], &sdt[i * QRUOV_V], &pi1[k * QRUOV_V], QRUOV_V);
        for (int j = i; j < QRUOV_M; j++) {
            xgf a, b, c, zero = {{0}};
            xgf_dot(&a, row, &sdt[j * QRUOV_V], QRUOV_V);
            xgf_sub(&a, &zero, &a);
            xgf_dot(&b, &sdt[i * QRUOV_V], &pi2t[j * QRUOV_V], QRUOV_V);
            xgf_dot(&c, &sdt[j * QRUOV_V], &pi2t[i * QRUOV_V], QRUOV_V);
            xgf_add(&a, &a, &b);
            xgf_add(&pi3[i * QRUOV_M + j], &a, &c);
        }
    }
    secure_zero(row, sizeof(row));
}

/* Store the PC R3 normalized-U decomposition, including zero multipliers
 * after skipped pivot columns. Free variables use its descending-column order. */
int gf_LU_decompose(uint8_t *lu, uint8_t *permutation, uint8_t *index, int dim)
{
    int rank = 0;
    for (int i = 0; i < dim; i++) permutation[i] = (uint8_t)i;
    for (int col = 0; col < dim && rank < dim; col++) {
        int pivot = rank;
        while (pivot < dim && lu[pivot * dim + col] == 0) pivot++;
        if (pivot == dim) continue;
        if (pivot != rank) {
            for (int j = 0; j < dim; j++) {
                uint8_t tmp = lu[pivot * dim + j];
                lu[pivot * dim + j] = lu[rank * dim + j];
                lu[rank * dim + j] = tmp;
            }
            uint8_t tmp = permutation[pivot];
            permutation[pivot] = permutation[rank];
            permutation[rank] = tmp;
        }
        index[rank] = (uint8_t)col;
        uint8_t *row = lu + rank * dim;
        uint8_t value = row[col], inv = gf_inv(value);
        row[rank] = value;
        for (int j = col + 1; j < dim; j++) row[j] = gf_mul(row[j], inv);
        for (int i = rank + 1; i < dim; i++) {
            uint8_t *target = lu + i * dim;
            uint8_t mul = target[col];
            target[rank] = mul;
            for (int j = col + 1; j < dim; j++) target[j] = gf_sub(target[j], gf_mul(mul, row[j]));
        }
        rank++;
    }
    return rank;
}
static void forward(const uint8_t *lu, const uint8_t *p, const uint8_t *rhs,
                     uint8_t *y, int dim, int rank)
{
    for (int i = 0; i < rank; i++) {
        uint32_t acc = 0;
        for (int j = 0; j < i; j++) acc += (uint32_t)lu[i * dim + j] * y[j];
        y[i] = gf_mul(gf_sub(rhs[p[i]], gf_reduce(acc)), gf_inv(lu[i * dim + i]));
    }
}
int gf_check_consistency(const uint8_t *lu, const uint8_t *p, const uint8_t *rhs, int rank)
{
    uint8_t y[QRUOV_m] = {0};
    forward(lu, p, rhs, y, QRUOV_m, rank);
    for (int i = rank; i < QRUOV_m; i++) {
        uint32_t acc = 0;
        for (int j = 0; j < rank; j++) acc += (uint32_t)lu[i * QRUOV_m + j] * y[j];
        if (gf_reduce(acc) != rhs[p[i]]) return 0;
    }
    return true;
}
void gf_LU_solve(const uint8_t *lu, const uint8_t *p, const uint8_t *index,
                 const uint8_t *rhs, uint8_t *x, int dim, int rank)
{
    uint8_t y[QRUOV_m] = {0}, free_values[QRUOV_m];
    memcpy(free_values, x, (size_t)dim);
    forward(lu, p, rhs, y, dim, rank);
    int pivot = rank - 1, free_pos = 0;
    for (int col = dim - 1; col >= 0; col--) {
        if (pivot >= 0 && col == index[pivot]) {
            uint32_t acc = 0;
            for (int j = col + 1; j < dim; j++) acc += (uint32_t)lu[pivot * dim + j] * x[j];
            x[col] = gf_sub(y[pivot--], gf_reduce(acc));
        } else x[col] = free_values[free_pos++];
    }
    secure_zero(y, sizeof(y));
    secure_zero(free_values, sizeof(free_values));
}
void sig_gen(xgf *out, const xgf *sdt, const xgf *y, const uint8_t *oil)
{
    xgf x[QRUOV_M];
    for (int i = 0; i < QRUOV_M; i++) memcpy(x[i].c, oil + i * QRUOV_L, QRUOV_L);
    for (int i = 0; i < QRUOV_V; i++) {
        xgf sum = {{0}}, tmp;
        for (int j = 0; j < QRUOV_M; j++) {
            xgf_mul(&tmp, &sdt[j * QRUOV_V + i], &x[j]);
            xgf_add(&sum, &sum, &tmp);
        }
        xgf_sub(&out[i], &y[i], &sum);
    }
    memcpy(out + QRUOV_V, x, sizeof(x));
    secure_zero(x, sizeof(x));
}
