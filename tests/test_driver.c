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
