#include <stdint.h>
#include <string.h>
#include "params.h"
#include "gf.h"
#include "memio.h"
#include "qrop.h"

void gf_eliminate_row_asm(uint8_t *__restrict row_target,
                          const uint8_t *__restrict row_pivot,
                          int start, int dim, uint8_t factor);

/* FOR KEYGEN */
static void xgf_neg_SdT_Pi1_Sd(xgf *C, const xgf *SdT, const xgf *Pi1)
{
    // move from stack area to BSS area
    static xgf keygen_TMP[QRUOV_V] __attribute__((aligned(4)));

    for (int i = 0; i < QRUOV_M; i++)
    {
        /* TMP = SdT[i,*] * Pi1^T */
        xgf_matrix_mul_transposed(keygen_TMP, &SdT[i * QRUOV_V], Pi1, 1, QRUOV_V, QRUOV_V);

        /* C[i,j] = - dot(TMP_row, SdT[j,*]) */
        for (int j = i; j < QRUOV_M; j++) // symmetric
        {
            XGF_DOT(&C[i * QRUOV_M + j], keygen_TMP, &SdT[j * QRUOV_V]);
            xgf_sub(&C[i * QRUOV_M + j], 0, C[i * QRUOV_M + j]);
        }
    }

    secure_zero(keygen_TMP, sizeof(keygen_TMP));
}

static void xgf_SdT_Pi2_plus_Pi2T_Sd_acc(xgf *C, const xgf *SdT, const xgf *Pi2T)
{
    for (int i = 0; i < QRUOV_M; i++)
    {
        for (int j = i; j < QRUOV_M; j++) // symmetric
        {
            xgf SdT_Pi2_ij;
            XGF_DOT(&SdT_Pi2_ij, &SdT[i * QRUOV_V], &Pi2T[j * QRUOV_V]);

            if (i == j)
            {
                xgf_add_mul(&C[i * QRUOV_M + j],
                            C[i * QRUOV_M + j],
                            SdT_Pi2_ij,
                            SdT_Pi2_ij);
                continue;
            }

            xgf SdT_Pi2_ji;
            XGF_DOT(&SdT_Pi2_ji, &SdT[j * QRUOV_V], &Pi2T[i * QRUOV_V]);
            xgf_add_mul(&C[i * QRUOV_M + j],
                        C[i * QRUOV_M + j],
                        SdT_Pi2_ij,
                        SdT_Pi2_ji);
        }
    }
}

void generate_Pi3(xgf *Pi3, const xgf *SdT, const xgf *Pi1, const xgf *Pi2T)
{
    xgf_neg_SdT_Pi1_Sd(Pi3, SdT, Pi1);
    xgf_SdT_Pi2_plus_Pi2T_Sd_acc(Pi3, SdT, Pi2T);
}

/* FOR SIGN */
static int gf_find_pivot_row(const uint8_t *LU, int col, int start_row, int dim)
{
    for (int r = start_row; r < dim; r++)
    {
        if (LU[r * dim + col] != 0u)
        {
            return r;
        }
    }
    return dim;
}

static void gf_swap(uint8_t *a, uint8_t *b)
{
    uint8_t tmp = *a;
    *a = *b;
    *b = tmp;
}

static void gf_swap_rows(uint8_t *LU, int row1, int row2, int dim)
{
    for (int i = 0; i < dim; i++)
    {
        gf_swap(&LU[row1 * dim + i], &LU[row2 * dim + i]);
    }
}

int gf_LU_decompose(uint8_t *LU, uint8_t *P, uint8_t *index, int dim)
{
    int rank = 0;
    int col = 0;

    for (int i = 0; i < dim; i++)
    {
        P[i] = (uint8_t)i;
    }

    for (int row = 0; row < dim && col < dim;)
    {

        int pivot_row = gf_find_pivot_row(LU, col, row, dim);
        if (pivot_row == dim)
        {
            col++;
            continue;
        }

        index[rank++] = (uint8_t)col;

        if (pivot_row != row)
        {
            gf_swap_rows(LU, row, pivot_row, dim);
            gf_swap(&P[row], &P[pivot_row]);
        }

        uint8_t *pivot = LU + row * dim;
        uint32_t inv = gf_inv(pivot[col]);

        for (int j = row + 1; j < dim; j++)
        {
            uint8_t *target = LU + j * dim;
            uint32_t factor = gf_mul(target[col], inv);
            /* Store every lower-triangular multiplier, including zero.
             * When pivot columns are skipped, target[row] may hold old data. */
            target[row] = (uint8_t)factor;
            if (factor == 0u)
            {
                continue;
            }

            gf_eliminate_row_asm(target, pivot, col + 1, dim, (uint8_t)factor);
        }

        row++;
        col++;
    }

    return rank;
}

int gf_check_consistency(const uint8_t *LU, const uint8_t *P,
                               const uint8_t *t, int rank)
{
    uint8_t y[QRUOV_m];

    for (int i = 0; i < QRUOV_m; i++)
    {
        uint32_t acc = 0;
        const uint8_t *Lrow = LU + i * QRUOV_m;

        for (int j = 0; j < i && j < rank; j++)
        {
            acc += (uint32_t)Lrow[j] * (uint32_t)y[j];
        }

        if (i < rank)
        {
            y[i] = (uint8_t)gf_sub(t[P[i]], gf_reduce(acc));
        }
        else
        {
            if (gf_reduce(acc) != t[P[i]])
            {
                return 0;
            }
        }
    }

    return true;
}

static void gf_forward_substitute(const uint8_t *LU, const uint8_t *P,
                           const uint8_t *b, uint8_t *y,
                           int dim, int rank)
{
    for (int i = 0; i < rank; i++)
    {
        uint32_t acc = 0;
        const uint8_t *Lrow = LU + i * dim;

        for (int j = 0; j < i; j++)
        {
            acc += (uint32_t)Lrow[j] * (uint32_t)y[j];
        }
        y[i] = (uint8_t)gf_sub(b[P[i]], gf_reduce(acc));
    }
}

static void gf_backward_substitute(const uint8_t *LU, const uint8_t *index,
                            const uint8_t *y, uint8_t *x,
                            int dim, int rank)
{
    for (int r = rank - 1; r >= 0; r--)
    {
        uint32_t c = index[r];
        const uint8_t *Urow = LU + r * dim;

        uint32_t acc = 0;
        for (int k = c + 1u; k < dim; k++)
        {
            acc += (uint32_t)Urow[k] * (uint32_t)x[k];
        }

        uint8_t t = (uint8_t)gf_reduce(acc);
        uint8_t sum = (uint8_t)gf_sub(y[r], t);
        x[c] = (uint8_t)gf_mul(sum, gf_inv(Urow[c]));
    }
}

void gf_LU_solve(const uint8_t *LU, const uint8_t *P, const uint8_t *index,
                 const uint8_t *b, uint8_t *x,
                 int dim, int rank)
{
    uint8_t y[QRUOV_m] = {0};

    gf_forward_substitute(LU, P, b, y, dim, rank);
#ifdef QRUOV_R3_PORT
    if (rank < dim)
    {
        /* PC R3 consumes candidates from the beginning for non-pivot columns
         * in descending column order. Preserve them before overwriting x. */
        uint8_t free_values[QRUOV_m];
        memcpy(free_values, x, (size_t)dim);
        int pivot = rank - 1;
        int free_pos = 0;
        for (int col = dim - 1; col >= 0; col--)
        {
            if (pivot >= 0 && col == index[pivot])
            {
                pivot--;
            }
            else
            {
                x[col] = free_values[free_pos++];
            }
        }
        secure_zero(free_values, sizeof(free_values));
    }
#endif
    gf_backward_substitute(LU, index, y, x, dim, rank);
}

void sig_gen(xgf *out, const xgf *SdT, const xgf *y, const uint8_t x[QRUOV_m])
{
    xgf x_ext[QRUOV_M];
    for (int i = 0; i < QRUOV_M; i++)
    {
        uint8_t a0 = x[i * QRUOV_L + 0];
        uint8_t a1 = x[i * QRUOV_L + 1];
        uint8_t a2 = x[i * QRUOV_L + 2];
        x_ext[i] = XGF_ENCODE(a0, a1, a2);
    }

    for (int i = 0; i < QRUOV_V; i++)
    {
        uint32_t acc0 = 0, acc1 = 0, acc2 = 0;
        for (int j = 0; j < QRUOV_M; j++)
        {
            uint32_t tmp0, tmp1, tmp2;
            xgf_mul_unreduced(&tmp0, &tmp1, &tmp2, SdT[j * QRUOV_V + i], x_ext[j]);
            acc0 += tmp0;
            acc1 += tmp1;
            acc2 += tmp2;
        }

        xgf t = XGF_ENCODE(gf_reduce(acc0), gf_reduce(acc1), gf_reduce(acc2));
        xgf_sub(&out[i], y[i], t);
    }

    (void)memcpy(&out[QRUOV_V], x_ext, sizeof(xgf) * (size_t)QRUOV_M);
}
