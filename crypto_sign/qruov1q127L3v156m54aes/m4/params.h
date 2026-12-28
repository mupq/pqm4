#ifndef PARAMS_H
#define PARAMS_H

#define PRG_MODE AES
#define SECURITY_LEVEL 1
#define QRUOV_PK_USE_PUBLICINPUTS_FAST
#define QRUOV_R3_PORT 1

/* PRG MODE */
#define SHAKE 1
#define AES 2

/* Parameter: q=127, L=3 */
/* Common parameters */
#define MU_LEN             64    // Length of message representative

// Characteristic q
#define QRUOV_q           127u   // Modulus: q = 2^n - 1, a Mersenne prime (used as the field GF(q))
#define QRUOV_q_LOG         7    // Derived: log2(q+1)
#define QRUOV_delta 2

/* Round 3 separates public, secret, and signature-salt seed lengths. */
#define SEED_PK_LEN         16
#define SEED_SK_LEN         32

// Irreducible Polynomial: f(x) = x^L - alpha*x^reduction_pos - beta
#define QRUOV_L             3    // Extension degree: GF(q^L)

// Computed parameters
#define QRUOV_n (QRUOV_v + QRUOV_m)
#define QRUOV_N (QRUOV_n / QRUOV_L)
#define QRUOV_V (QRUOV_v / QRUOV_L)        
#define QRUOV_M (QRUOV_m / QRUOV_L)

// Parameters for memory I/O
#define P3_BITSTREAM_SIZE \
    (QRUOV_q_LOG * (QRUOV_m * QRUOV_m * (QRUOV_m + QRUOV_L)) / (2 * QRUOV_L))
#define Pi3_BITSTREAM_SIZE \
    (P3_BITSTREAM_SIZE / QRUOV_m)
#define QRUOV_PK_LEN \
    ((P3_BITSTREAM_SIZE + 7) / 8 + SEED_PK_LEN)
#define QRUOV_SK_LEN SEED_SK_LEN
#define QRUOV_SIG_LEN ((QRUOV_q_LOG * QRUOV_n + 7) / 8 + SALT_LEN)

#define VEC1_LEN      QRUOV_n1
#define VEC2_LEN      QRUOV_n2
#define VEC3_LEN      (3 * (QRUOV_M * (QRUOV_M + 1) / 2))
#define VEC3_P8       (VEC3_LEN % 8)      

/* Parameters per Secrity Level */
#if SECURITY_LEVEL == 1
/*************************************************
* Security Level 1 Parameters
*************************************************/
// Main parameters
#define SALT_LEN        16
#define QRUOV_v        156    // Number of vinegar variables
#define QRUOV_m         54    // Number of oil variables

// Rejection Sampling parameters
#define QRUOV_n1      4134    // Derived: n1 = L * V * (V + 1) / 2
#define QRUOV_n2      2808    // Derived: n2 = L * V * M
#define QRUOV_n3        54    // Derived: n3 = m
#define QRUOV_n4       156    // Derived: n4 = v

#define QRUOV_tau_n1    4267    // Derived: tau(n1)
#define QRUOV_tau_n2    2916    // Derived: tau(n2)
#define QRUOV_tau_m      82    // Derived: tau(n3)
#define QRUOV_tau_v     192    // Derived: tau(n4)

#elif SECURITY_LEVEL == 3
/*************************************************
* Security Level 3 Parameters
*************************************************/
// Main parameters
#define SALT_LEN        24
#define QRUOV_v        228
#define QRUOV_m         78

// Rejection Sampling parameters
#define QRUOV_n1      8778
#define QRUOV_n2      5928
#define QRUOV_n3        78
#define QRUOV_n4       228

#define QRUOV_tau_n1    9020
#define QRUOV_tau_n2    6123
#define QRUOV_tau_m     120
#define QRUOV_tau_v     283

#elif SECURITY_LEVEL == 5
/*************************************************
* Security Level 5 Parameters
*************************************************/
// Main parameters
#define SALT_LEN        32
#define QRUOV_v        306
#define QRUOV_m        105

// Rejection Sampling parameters
#define QRUOV_n1     15759
#define QRUOV_n2     10710
#define QRUOV_n3       105
#define QRUOV_n4       306

#define QRUOV_tau_n1   16144
#define QRUOV_tau_n2   11018
#define QRUOV_tau_m     162
#define QRUOV_tau_v     380

#endif  // Secrity Level
#endif
