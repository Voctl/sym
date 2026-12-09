#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static char *read_spec(void){
    const char *paths[] = {"docs/ir-spec.md", "../docs/ir-spec.md"};
    for (size_t p = 0; p < sizeof(paths) / sizeof(paths[0]); p++){
        FILE *file = fopen(paths[p], "rb");
        if (!file)
            continue;
        size_t capacity = 4096;
        size_t length = 0;
        char *buffer = malloc(capacity);
        assert(buffer != NULL);
        size_t n;
        while ((n = fread(buffer + length, 1, capacity - length - 1, file)) > 0){
            length += n;
            if (capacity - length < 2){
                capacity *= 2;
                char *next = realloc(buffer, capacity);
                assert(next != NULL);
                buffer = next;
            }
        }
        buffer[length] = '\0';
        fclose(file);
        return buffer;
    }
    return NULL;
}
static void test_spec_covers_opcodes(void){
    char *spec = read_spec();
    assert(spec != NULL);
    const char *opcodes[] = {
        "IR_CONST", "IR_LOAD", "IR_STORE", "IR_UNARY", "IR_BINARY",
        "IR_CALL", "IR_LABEL", "IR_JUMP", "IR_BRANCH", "IR_RETURN",
        "IR_MOV", "IR_DECLARE"
    };
    for (size_t i = 0; i < sizeof(opcodes) / sizeof(opcodes[0]); i++)
        assert(strstr(spec, opcodes[i]) != NULL);
    assert(strstr(spec, "function main#0():") != NULL);
    assert(strstr(spec, "declare x#0") != NULL);
    assert(strstr(spec, "## 14. Conformance checklist") != NULL);
    free(spec);
}
int main(void){
    test_spec_covers_opcodes();
    puts("documentation tests passed");
    return 0;
}
