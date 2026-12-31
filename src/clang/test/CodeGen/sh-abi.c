// RUN: %clang_cc1 -triple sh-elf -emit-llvm -o - %s | FileCheck %s
// The calling convention of sh-elf-gcc -m2.

struct S1 { char c; };          // in r0
struct S4 { int i; };
struct S8 { int a, b; };        // in r0 and r1
struct S3 { char c[3]; };       // in memory: the size
struct A4 { char c[4]; };       // the alignment
struct M8 { char c[3]; int i; };// a member that has the size of no integer
struct N8 { char c[4]; int i; };
struct S12 { int a[3]; };

// CHECK: define{{.*}} i8 @s1()
struct S1 s1(void) { struct S1 s = {1}; return s; }
// CHECK: define{{.*}} i32 @s4()
struct S4 s4(void) { struct S4 s = {1}; return s; }
// CHECK: define{{.*}} [2 x i32] @s8()
struct S8 s8(void) { struct S8 s = {1}; return s; }
// CHECK: define{{.*}} void @s3(ptr{{.*}} sret(%struct.S3)
struct S3 s3(void) { struct S3 s = {1}; return s; }
// CHECK: define{{.*}} void @a4(ptr{{.*}} sret(%struct.A4)
struct A4 a4(void) { struct A4 s = {1}; return s; }
// CHECK: define{{.*}} void @m8(ptr{{.*}} sret(%struct.M8)
struct M8 m8(void) { struct M8 s = {1}; return s; }
// CHECK: define{{.*}} [2 x i32] @n8()
struct N8 n8(void) { struct N8 s = {1}; return s; }
// CHECK: define{{.*}} void @arg([3 x i32]
void arg(struct S12 s) {}
