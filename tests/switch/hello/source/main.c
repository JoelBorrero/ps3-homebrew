/* Hello world for libnx (ticket 005). Written for this project.
 * Prints a greeting and a frame counter on the console; + exits.
 * Ticket 024 replaces these libnx calls by symbol, so keep them plain. */
#include <stdio.h>
#include <switch.h>

int main(int argc, char **argv)
{
    (void)argc;
    (void)argv;

    consoleInit(NULL);

    /* One player, standard controller styles; the default pad reads handheld and player 1. */
    padConfigureInput(1, HidNpadStyleSet_NpadStandard);
    PadState pad;
    padInitializeDefault(&pad);

    printf("hello from libnx\n");
    printf("press + to exit\n");

    unsigned frame = 0;
    while (appletMainLoop()) {
        padUpdate(&pad);
        if (padGetButtonsDown(&pad) & HidNpadButton_Plus)
            break;
        /* Row 4, column 1 (ANSI cursor position), so the counter overwrites itself. */
        printf("\x1b[4;1Hframe %u", frame);
        frame++;
        consoleUpdate(NULL);
    }

    consoleExit(NULL);
    return 0;
}
