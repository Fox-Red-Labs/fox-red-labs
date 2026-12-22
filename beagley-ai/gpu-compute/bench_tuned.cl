// Draft kernels for job 06 (not compiled yet). Same row-major N x N SGEMM as bench_cl.cpp's gemmv, bigger register blocks.
// N must be a multiple of 8. Global size: gemm8x4 -> (N/4, N/8); gemm8x8 -> (N/8, N/8).
typedef float T; typedef float4 T4;

__kernel void gemm8x4(const int N, __global const T* A, __global const T* B, __global T* C){
  int col = get_global_id(0) * 4, row = get_global_id(1) * 8;
  T4 a0=(T4)(0),a1=(T4)(0),a2=(T4)(0),a3=(T4)(0),a4=(T4)(0),a5=(T4)(0),a6=(T4)(0),a7=(T4)(0);
  for (int k = 0; k < N; k += 4) {
    for (int u = 0; u < 4; u++) {
      T4 b = *((__global const T4*)(B + (k + u) * N + col));
      a0 = fma((T4)(A[(row+0)*N + k+u]), b, a0); a1 = fma((T4)(A[(row+1)*N + k+u]), b, a1);
      a2 = fma((T4)(A[(row+2)*N + k+u]), b, a2); a3 = fma((T4)(A[(row+3)*N + k+u]), b, a3);
      a4 = fma((T4)(A[(row+4)*N + k+u]), b, a4); a5 = fma((T4)(A[(row+5)*N + k+u]), b, a5);
      a6 = fma((T4)(A[(row+6)*N + k+u]), b, a6); a7 = fma((T4)(A[(row+7)*N + k+u]), b, a7);
    }
  }
  *((__global T4*)(C + (row+0)*N + col)) = a0; *((__global T4*)(C + (row+1)*N + col)) = a1;
  *((__global T4*)(C + (row+2)*N + col)) = a2; *((__global T4*)(C + (row+3)*N + col)) = a3;
  *((__global T4*)(C + (row+4)*N + col)) = a4; *((__global T4*)(C + (row+5)*N + col)) = a5;
  *((__global T4*)(C + (row+6)*N + col)) = a6; *((__global T4*)(C + (row+7)*N + col)) = a7;
}

// 8 rows x 8 columns: two float4 of B per k, 16 accumulators
__kernel void gemm8x8(const int N, __global const T* A, __global const T* B, __global T* C){
  int col = get_global_id(0) * 8, row = get_global_id(1) * 8;
  T4 c[8][2];
  for (int i = 0; i < 8; i++) { c[i][0] = (T4)(0); c[i][1] = (T4)(0); }
  for (int k = 0; k < N; k++) {
    T4 b0 = *((__global const T4*)(B + k * N + col)), b1 = *((__global const T4*)(B + k * N + col + 4));
    for (int i = 0; i < 8; i++) { T a = A[(row + i) * N + k]; c[i][0] = fma((T4)(a), b0, c[i][0]); c[i][1] = fma((T4)(a), b1, c[i][1]); }
  }
  for (int i = 0; i < 8; i++) { *((__global T4*)(C + (row+i)*N + col)) = c[i][0]; *((__global T4*)(C + (row+i)*N + col + 4)) = c[i][1]; }
}
