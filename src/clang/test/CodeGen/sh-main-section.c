// RUN: %clang_cc1 -triple sh-elf -O2 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple sh-elf -O2 -ffreestanding -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -triple sh-elf -emit-llvm -o - %s | FileCheck --check-prefix=O0 %s

// gcc has main in .text.startup when it optimizes.
// CHECK: define{{.*}} @main(){{.*}} section ".text.startup"
// O0-NOT: section "
int main(void) { return 0; }
// CHECK-NOT: section "
int other(void) { return 0; }
