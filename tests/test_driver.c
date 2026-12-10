#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__x86_64__) && defined(__linux__)
#include <sys/wait.h>
#include <unistd.h>
static char compiler_path[512];
static const char *find_compiler(void){
    static const char *candidates[] = {"build/symc", "./build/symc", "../build/symc", "build/sym", "../build/sym"};
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++){
        if (access(candidates[i], X_OK) == 0){
            snprintf(compiler_path, sizeof(compiler_path), "%s", candidates[i]);
            return compiler_path;
        }
    }
    return NULL;
}
static void tmp_path(char *buffer, size_t capacity, const char *name){
    const char *dir = getenv("TMPDIR");
    if (!dir || !dir[0])
        dir = "/tmp";
    snprintf(buffer, capacity, "%s/%s", dir, name);
}
static int run_command(const char *command){
    int status = system(command);
    if (status == -1)
        return -1;
    if (WIFEXITED(status))
        return WEXITSTATUS(status);
    return -1;
}
static int file_contains(const char *path, const char *needle){
    FILE *file = fopen(path, "rb");
    if (!file)
        return 0;
    char buffer[65536];
    size_t length = fread(buffer, 1, sizeof(buffer) - 1, file);
    buffer[length] = '\0';
    fclose(file);
    return strstr(buffer, needle) != NULL;
}
static void write_text(const char *path, const char *text){
    FILE *file = fopen(path, "wb");
    assert(file != NULL);
    assert(fwrite(text, 1, strlen(text), file) == strlen(text));
    fclose(file);
}
static double read_double_output(const char *path){
    FILE *file = fopen(path, "rb");
    assert(file != NULL);
    char buffer[256];
    size_t length = fread(buffer, 1, sizeof(buffer) - 1, file);
    buffer[length] = '\0';
    fclose(file);
    char *end = NULL;
    double value = strtod(buffer, &end);
    assert(end != buffer);
    return value;
}
static void compile_and_run(const char *compiler, const char *source_name, const char *source, double expected){
    char src_path[512];
    char exe_path[1024];
    char out_path[512];
    char cmd[4096];
    tmp_path(src_path, sizeof(src_path), source_name);
    snprintf(exe_path, sizeof(exe_path), "%s.exe", src_path);
    tmp_path(out_path, sizeof(out_path), "sym_driver_out.txt");
    write_text(src_path, source);
    snprintf(cmd, sizeof(cmd), "%s %s -o %s", compiler, src_path, exe_path);
    assert(run_command(cmd) == 0);
    snprintf(cmd, sizeof(cmd), "%s > %s", exe_path, out_path);
    assert(run_command(cmd) == 0);
    double got = read_double_output(out_path);
    assert(got == expected);
}
static void compile_and_exit(const char *compiler, const char *source_name, const char *source, int expected_status){
    char src_path[512];
    char exe_path[1024];
    char cmd[4096];
    tmp_path(src_path, sizeof(src_path), source_name);
    snprintf(exe_path, sizeof(exe_path), "%s.exe", src_path);
    write_text(src_path, source);
    snprintf(cmd, sizeof(cmd), "%s %s -o %s", compiler, src_path, exe_path);
    assert(run_command(cmd) == 0);
    int status = system(exe_path);
    assert(status != -1);
    assert(WIFEXITED(status));
    assert(WEXITSTATUS(status) == expected_status);
}
static void test_help_version_and_invalid(void){
    const char *compiler = find_compiler();
    assert(compiler != NULL);
    char out_path[512];
    char err_path[512];
    char cmd[4096];
    tmp_path(out_path, sizeof(out_path), "sym_driver_help.txt");
    snprintf(cmd, sizeof(cmd), "%s --help > %s", compiler, out_path);
    assert(run_command(cmd) == 0);
    assert(file_contains(out_path, "Usage: symc"));
    snprintf(cmd, sizeof(cmd), "%s --version > %s", compiler, out_path);
    assert(run_command(cmd) == 0);
    assert(file_contains(out_path, "symc 1.0.0"));
    tmp_path(err_path, sizeof(err_path), "sym_driver_err.txt");
    snprintf(cmd, sizeof(cmd), "%s --bogus 2> %s", compiler, err_path);
    assert(run_command(cmd) != 0);
    snprintf(cmd, sizeof(cmd), "%s /nonexistent_dir/missing.sym -o /tmp/whatever_out 2> %s", compiler, err_path);
    assert(run_command(cmd) != 0);
    assert(file_contains(err_path, "load"));
}
static void test_compile_and_run(void){
    const char *compiler = find_compiler();
    assert(compiler != NULL);
    compile_and_run(compiler, "sym_driver_arith.sym", "{ let x = 10; let y = 20; x + y * 2 }", 50);
    compile_and_run(compiler, "sym_driver_shadow.sym", "{ let x = 1; { let x = 2 }; x }", 1);
    compile_and_run(compiler, "sym_driver_fact.sym", "{ fn fact(n) { if (n <= 1) { return 1 } return n * fact(n - 1) } fact(6) }", 720);
    compile_and_run(compiler, "sym_driver_while.sym", "{ let i = 0; let acc = 0; while (i < 5) { acc = acc + i; i = i + 1 } acc }", 10);
    compile_and_run(compiler, "sym_driver_builtins.sym", "{ pow(2, 10) + sqrt(49) }", 1031);
    compile_and_run(compiler, "sym_driver_capture.sym", "{ let c = 0; fn inc() { c = c + 1; return c } inc() + inc() + inc() }", 6);
    /* Values live across calls must survive callee clobbers: several
     * locals stay live while nested and recursive calls execute. */
    compile_and_run(compiler, "sym_driver_live_across.sym", "{ fn g(x) { return x * 2 } let a = 1; let b = 2; let c = 3; let d = 4; let e = g(a) + g(b) + g(c) + g(d); a * 1000 + b * 100 + c * 10 + d + e }", 1254);
    compile_and_run(compiler, "sym_driver_multiarg.sym", "{ fn f(a, b, c, d, e, g, h) { return a + b * 2 + c * 3 + d * 4 + e * 5 + g * 6 + h * 7 } f(1, 2, 3, 4, 5, 6, 7) }", 140);
    compile_and_run(compiler, "sym_driver_fib_calls.sym", "{ fn fib(n) { if (n < 2) { return n } return fib(n - 1) + fib(n - 2) } fib(15) }", 610);
    compile_and_run(compiler, "sym_driver_nested_call.sym", "{ fn inner(x) { return x + 1 } fn outer(y) { return inner(y) * inner(y + 1) } let keep = 5; outer(keep) + keep }", 47);
    compile_and_run(compiler, "sym_driver_pow_live.sym", "{ let a = pow(2, 3); let b = pow(a, 2); a + b }", 72);
    compile_and_run(compiler, "sym_driver_typed_add.sym", "{ fn add(a: i64, b: i64) -> i64 { return a + b } to_f64(add(40, 2)) }", 42);
    compile_and_run(compiler, "sym_driver_typed_fact.sym", "{ fn fact(n: i64) -> i64 { if (n <= 1) { return 1 } return n * fact(n - 1) } to_f64(fact(10)) }", 3628800);
    compile_and_run(compiler, "sym_driver_typed_loop.sym", "{ let s: i64 = 0; let i: i64 = 1; while (i <= 100) { s = s + i; i = i + 1 } to_f64(s) }", 5050);
    compile_and_exit(compiler, "sym_driver_main_zero.sym", "fn main() -> i32 { return 0; }", 0);
    compile_and_exit(compiler, "sym_driver_main_even.sym", "fn is_even(n: i64) -> bool { return n % 2 == 0; } fn main() -> i32 { if is_even(42) { return 0; } return 1; }", 0);
    compile_and_exit(compiler, "sym_driver_main_odd.sym", "fn is_even(n: i64) -> bool { return n % 2 == 0; } fn main() -> i32 { if is_even(41) { return 0; } return 1; }", 1);
    compile_and_exit(compiler, "sym_driver_main_300.sym", "fn main() -> i32 { return 300; }", 44);
    compile_and_exit(compiler, "sym_driver_main_neg.sym", "fn main() -> i32 { return -1; }", 255);
    compile_and_exit(compiler, "sym_driver_main_bool_live.sym", "fn pos(x: i64) -> bool { return x > 0; } fn main() -> i32 { let b: bool = pos(5); let y: i64 = 40 + 2; if (b && y == 42) { return 7; } return 3; }", 7);
    compile_and_run(compiler, "sym_driver_ptr_read.sym", "{ let x: i64 = 42; let p: *i64 = &x; *p }", 42);
    compile_and_run(compiler, "sym_driver_ptr_write.sym", "{ let x: i64 = 40; let p: *i64 = &x; *p = *p + 2; x }", 42);
    compile_and_run(compiler, "sym_driver_ptr_param.sym", "{ fn inc(p: *i64) -> i64 { *p = *p + 1; return *p } let x: i64 = 41; inc(&x) + x }", 84);
    compile_and_run(compiler, "sym_driver_ptr_alias.sym", "{ let x: i64 = 0; let p: *i64 = &x; let q: *i64 = &x; *p = 7; *q }", 7);
    compile_and_run(compiler, "sym_driver_ptr_live_call.sym", "{ fn g(x: i64) -> i64 { return x * 2 } let a: i64 = 1; let b: i64 = 2; let p: *i64 = &a; let s: i64 = g(b) + g(a); *p + s }", 7);
    compile_and_run(compiler, "sym_driver_array_sum.sym", "{ let a: [i64; 5] = [1, 2, 3, 4, 5]; let s: i64 = 0; let i: i64 = 0; while (i < 5) { s = s + a[i]; i = i + 1 } s }", 15);
    compile_and_run(compiler, "sym_driver_array_ptr.sym", "{ let a: [i64; 4] = [10, 20, 30, 40]; let p: *i64 = &a[0]; p[2] }", 30);
    compile_and_run(compiler, "sym_driver_array_bool.sym", "{ let a: [bool; 3] = [true, false, true]; if (a[0] && a[2]) { 1 } else { 0 } }", 1);
    compile_and_run(compiler, "sym_driver_capture_addr.sym", "{ let x: i64 = 1; fn set() -> i64 { let q: *i64 = &x; *q = 9; return x } set() + x }", 18);
}
static void test_object_only_and_dumps(void){
    const char *compiler = find_compiler();
    assert(compiler != NULL);
    char src_path[512];
    char obj_path[512];
    char mir_path[512];
    char machine_path[512];
    char code_path[512];
    char out_path[512];
    char cmd[4096];
    tmp_path(src_path, sizeof(src_path), "sym_driver_obj.sym");
    tmp_path(obj_path, sizeof(obj_path), "sym_driver_obj.o");
    tmp_path(mir_path, sizeof(mir_path), "sym_driver_dump_mir.txt");
    tmp_path(machine_path, sizeof(machine_path), "sym_driver_dump_machine.txt");
    tmp_path(code_path, sizeof(code_path), "sym_driver_dump_code.txt");
    tmp_path(out_path, sizeof(out_path), "sym_driver_obj.txt");
    write_text(src_path, "{ fn f(x) { return x + 1 } f(41) }");
    snprintf(cmd, sizeof(cmd), "%s -c %s -o %s --dump-mir %s --dump-machine %s --dump-code %s", compiler, src_path, obj_path, mir_path, machine_path, code_path);
    assert(run_command(cmd) == 0);
    assert(file_contains(mir_path, "function"));
    assert(file_contains(machine_path, "function"));
    assert(file_contains(code_path, ":"));
    snprintf(cmd, sizeof(cmd), "readelf -h %s > %s", obj_path, out_path);
    assert(run_command(cmd) == 0);
    assert(file_contains(out_path, "ELF64"));
}
static void test_io_program(void){
    const char *compiler = find_compiler();
    assert(compiler != NULL);
    char src_path[512];
    char exe_path[1024];
    char out_path[512];
    char cmd[4096];
    tmp_path(src_path, sizeof(src_path), "sym_driver_io.sym");
    snprintf(exe_path, sizeof(exe_path), "%s.exe", src_path);
    tmp_path(out_path, sizeof(out_path), "sym_driver_io.txt");
    write_text(src_path, "{ let x = input(); print(x * 2) }");
    snprintf(cmd, sizeof(cmd), "%s %s -o %s", compiler, src_path, exe_path);
    assert(run_command(cmd) == 0);
    snprintf(cmd, sizeof(cmd), "printf '21\\n' | %s > %s", exe_path, out_path);
    assert(run_command(cmd) == 0);
    assert(file_contains(out_path, "42"));
}
static void test_diagnostics(void){
    const char *compiler = find_compiler();
    assert(compiler != NULL);
    char src_path[512];
    char err_path[512];
    char exe_path[512];
    char cmd[4096];
    tmp_path(src_path, sizeof(src_path), "sym_driver_badparse.sym");
    tmp_path(err_path, sizeof(err_path), "sym_driver_badparse.txt");
    tmp_path(exe_path, sizeof(exe_path), "sym_driver_badparse_exe");
    write_text(src_path, "{ let x = ; }");
    snprintf(cmd, sizeof(cmd), "%s %s -o %s 2> %s", compiler, src_path, exe_path, err_path);
    assert(run_command(cmd) != 0);
    assert(file_contains(err_path, "parse"));
    assert(file_contains(err_path, "expected expression but found"));
    assert(file_contains(err_path, "-->"));
    assert(file_contains(err_path, "^"));
    tmp_path(src_path, sizeof(src_path), "sym_driver_badsem.sym");
    write_text(src_path, "{ y + 1 }");
    snprintf(cmd, sizeof(cmd), "%s %s -o %s 2> %s", compiler, src_path, exe_path, err_path);
    assert(run_command(cmd) != 0);
    assert(file_contains(err_path, "semantic"));
    assert(file_contains(err_path, "undefined variable 'y'"));
    tmp_path(src_path, sizeof(src_path), "sym_driver_pow.sym");
    write_text(src_path, "{ pow(2, 10) }");
    snprintf(cmd, sizeof(cmd), "SYM_RUNTIME_LIB=/nonexistent/libsymruntime.a %s %s -o %s 2> %s", compiler, src_path, exe_path, err_path);
    assert(run_command(cmd) != 0);
    assert(file_contains(err_path, "link"));
}
int main(void){
    test_help_version_and_invalid();
    test_compile_and_run();
    test_object_only_and_dumps();
    test_io_program();
    test_diagnostics();
    puts("compiler driver tests passed");
    return 0;
}
#else
int main(void){
    puts("compiler driver tests skipped (unsupported platform)");
    return 0;
}
#endif
