#include <lib.h>

bool run(const char *cmd);
void prompt();

int main() {
    char buffer[65];
    unsigned int at = 0;
    bool running = true;
    char c;
    
    prompt();
    do {
        switch (c = getchar()) {
            case '\r':
            case '\n':
                buffer[at] = '\0';
                running = run(buffer);
                if (running) {
                    putchar('\n');
                    prompt();
                    at = 0;
                }
                break;
            case '\b':
                if (at > 0) {
                    at -= 1;
                }
                break;
            case 255:
                putchar('\n');
                running = false;
                break;
            default:
                if (at + 1 < sizeof(buffer)) {
                    buffer[at++] = c;
                }
                break;
        }
    } while (running);
    printf("Goodbye!\n");
}

bool run(const char *cmd) {
    if (!strcmp(cmd, "quit")) {
        return false;
    }
    else if (strstartswith(cmd, "atoi")) {
        while (*cmd != ' ' && *cmd != '\0') cmd++;
        if (*cmd == ' ') {
            printf("You gave %d\n", atoi(cmd + 1));
        }
        else {
            printf("No value provided.\n");
        }
    }
    else {
        puts("Unknown command '");
        puts(cmd);
        puts("'.\n");
    }
    return true;
}

void prompt() {
    puts("~> ");
}
