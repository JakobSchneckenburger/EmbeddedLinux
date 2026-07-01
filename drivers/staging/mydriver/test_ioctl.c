#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/ioctl.h>

// IOCTL magic and command definitions (must match driver)
#define IOCTL_MAGIC 'L'
#define IOCTL_LED_SET _IOW(IOCTL_MAGIC, 1, int)
#define IOCTL_LED_GET _IOR(IOCTL_MAGIC, 2, int)

// LED selection
#define LED_GREEN 0
#define LED_RED   1

// IOCTL payload structure
struct led_ioctl {
    int led_select; /* 0 = GREEN, 1 = RED */
    int state;      /* 0 = off, 1 = on */
};

void print_usage(const char *prog)
{
    printf("Usage: %s <command> [options]\n", prog);
    printf("\nCommands:\n");
    printf("  set <led> <state>    - Set LED on/off (led: 0=GREEN, 1=RED; state: 0=OFF, 1=ON)\n");
    printf("  get <led>            - Get LED status (led: 0=GREEN, 1=RED)\n");
    printf("\nExamples:\n");
    printf("  %s set 0 1    - Turn green LED on\n", prog);
    printf("  %s set 1 0    - Turn red LED off\n", prog);
    printf("  %s get 0      - Get green LED status\n", prog);
}

int main(int argc, char *argv[])
{
    int fd;
    struct led_ioctl payload;
    const char *device = "/dev/mydriver";

    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    // Open device
    fd = open(device, O_RDWR);
    if (fd < 0) {
        perror("open");
        fprintf(stderr, "Failed to open %s\n", device);
        return 1;
    }

    // Handle commands
    if (strcmp(argv[1], "set") == 0) {
        if (argc < 4) {
            fprintf(stderr, "Error: 'set' requires LED number and state\n");
            print_usage(argv[0]);
            close(fd);
            return 1;
        }

        payload.led_select = atoi(argv[2]);
        payload.state = atoi(argv[3]);

        printf("Setting LED %d to %s\n", payload.led_select,
               payload.state ? "ON" : "OFF");

        if (ioctl(fd, IOCTL_LED_SET, &payload) < 0) {
            perror("ioctl IOCTL_LED_SET");
            close(fd);
            return 1;
        }

        printf("Success: LED %d set to %s\n", payload.led_select,
               payload.state ? "ON" : "OFF");

    } else if (strcmp(argv[1], "get") == 0) {
        if (argc < 3) {
            fprintf(stderr, "Error: 'get' requires LED number\n");
            print_usage(argv[0]);
            close(fd);
            return 1;
        }

        payload.led_select = atoi(argv[2]);
        payload.state = 0; // Initialize

        if (ioctl(fd, IOCTL_LED_GET, &payload) < 0) {
            perror("ioctl IOCTL_LED_GET");
            close(fd);
            return 1;
        }

        printf("LED %d status: %s\n", payload.led_select,
               payload.state ? "ON" : "OFF");

    } else {
        fprintf(stderr, "Unknown command: %s\n", argv[1]);
        print_usage(argv[0]);
        close(fd);
        return 1;
    }

    close(fd);
    return 0;
}
