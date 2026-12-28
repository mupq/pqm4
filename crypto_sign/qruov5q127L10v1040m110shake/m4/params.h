#ifndef QRUOV_L10_PARAMS_H
#define QRUOV_L10_PARAMS_H

#define SHAKE 1
#define AES 2
#define PRG_MODE SHAKE
#define SECURITY_LEVEL 5
#define QRUOV_R3_PORT 1
#define QRUOV_C_IMPLEMENTATION 1
#define QRUOV_q 127u
#define QRUOV_q_LOG 7
#define QRUOV_delta 2
#define QRUOV_L 10
#define QRUOV_fc 2
#define QRUOV_fe 3
#define QRUOV_fc0 1
#define QRUOV_perm(t) ((t) < QRUOV_fe ? QRUOV_fe - 1 - (t) : QRUOV_L + QRUOV_fe - 1 - (t))
#define MU_LEN 64
#define SEED_PK_LEN 16
#define SEED_SK_LEN 32

#if SECURITY_LEVEL == 1
#define QRUOV_v 540
#define QRUOV_m 60
#define SALT_LEN 16
#define QRUOV_tau_n1 15135
#define QRUOV_tau_n2 3357
#define QRUOV_tau_m 89
#define QRUOV_tau_v 594
#elif SECURITY_LEVEL == 3
#define QRUOV_v 820
#define QRUOV_m 90
#define SALT_LEN 24
#define QRUOV_tau_n1 34603
#define QRUOV_tau_n2 7600
#define QRUOV_tau_m 134
#define QRUOV_tau_v 902
#elif SECURITY_LEVEL == 5
#define QRUOV_v 1040
#define QRUOV_m 110
#define SALT_LEN 32
#define QRUOV_tau_n1 55473
#define QRUOV_tau_n2 11760
#define QRUOV_tau_m 168
#define QRUOV_tau_v 1148
#else
#error "Unsupported security level"
#endif

#define QRUOV_n (QRUOV_v + QRUOV_m)
#define QRUOV_N (QRUOV_n / QRUOV_L)
#define QRUOV_V (QRUOV_v / QRUOV_L)
#define QRUOV_M (QRUOV_m / QRUOV_L)
#define QRUOV_n1 (QRUOV_L * QRUOV_V * (QRUOV_V + 1) / 2)
#define QRUOV_n2 (QRUOV_L * QRUOV_V * QRUOV_M)
#define QRUOV_n3 QRUOV_m
#define QRUOV_n4 QRUOV_v
#define VEC1_LEN QRUOV_n1
#define VEC2_LEN QRUOV_n2
#define VEC3_LEN (QRUOV_L * QRUOV_M * (QRUOV_M + 1) / 2)
#define P3_BITSTREAM_SIZE (QRUOV_q_LOG * QRUOV_m * VEC3_LEN)
#define Pi3_BITSTREAM_SIZE (QRUOV_q_LOG * VEC3_LEN)
#define QRUOV_PK_LEN (SEED_PK_LEN + (P3_BITSTREAM_SIZE + 7) / 8)
#define QRUOV_SK_LEN SEED_SK_LEN
#define QRUOV_SIG_LEN (SALT_LEN + (QRUOV_q_LOG * QRUOV_n + 7) / 8)

#endif
