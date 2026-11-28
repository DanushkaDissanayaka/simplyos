#include "drivers/keyboard.h"
#include "arch/i386/idt.h"
#include "arch/i386/io.h"
#include "arch/i386/pic.h"
#include <stdint.h>

#define PS2_DATA_PORT   0x60
#define PS2_STATUS_PORT 0x64

#define SCANCODE_LSHIFT_PRESS   0x2A
#define SCANCODE_RSHIFT_PRESS   0x36
#define SCANCODE_LSHIFT_RELEASE 0xAA
#define SCANCODE_RSHIFT_RELEASE 0xB6
#define SCANCODE_CAPSLOCK       0x3A
#define SCANCODE_EXTENDED       0xE0

#define KEYBOARD_BUFFER_SIZE 128

static volatile char key_buffer[KEYBOARD_BUFFER_SIZE];
static volatile uint8_t buffer_head = 0;
static volatile uint8_t buffer_tail = 0;

static bool left_shift = false;
static bool right_shift = false;
static bool caps_lock = false;
static bool extended_prefix = false;

// US QWERTY Scan Code Set 1 (unshifted)
static const char scancode_normal[128] = {
    0,   0,  '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', '\b',
    '\t','q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\n',
    0,   'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', '\'','`',
    0,  '\\', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 0,
    '*', 0,  ' ', 0
};

// US QWERTY Scan Code Set 1 (shifted)
static const char scancode_shifted[128] = {
    0,   0,  '!', '@', '#', '$', '%', '^', '&', '*', '(', ')', '_', '+', '\b',
    '\t','Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', '{', '}', '\n',
    0,   'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', ':', '"', '~',
    0,   '|', 'Z', 'X', 'C', 'V', 'B', 'N', 'M', '<', '>', '?', 0,
    '*', 0,  ' ', 0
};

static void buffer_push(char c)
{
    uint8_t next = (uint8_t)((buffer_head + 1) % KEYBOARD_BUFFER_SIZE);
    if (next != buffer_tail)
    {
        key_buffer[buffer_head] = c;
        buffer_head = next;
    }
}

static void keyboard_irq_handler(registers_t* regs)
{
    (void)regs;

    uint8_t scancode = inb(PS2_DATA_PORT);

    if (scancode == SCANCODE_EXTENDED)
    {
        extended_prefix = true;
        return;
    }

    if (extended_prefix)
    {
        extended_prefix = false;

        // Support keypad Enter and keypad slash; ignore navigation/other extended keys
        if (scancode == 0x1C)
        {
            buffer_push('\n');
        }
        else if (scancode == 0x35)
        {
            buffer_push('/');
        }
        return;
    }

    if (scancode == SCANCODE_LSHIFT_PRESS)
    {
        left_shift = true;
        return;
    }
    if (scancode == SCANCODE_RSHIFT_PRESS)
    {
        right_shift = true;
        return;
    }
    if (scancode == SCANCODE_LSHIFT_RELEASE)
    {
        left_shift = false;
        return;
    }
    if (scancode == SCANCODE_RSHIFT_RELEASE)
    {
        right_shift = false;
        return;
    }
    if (scancode == SCANCODE_CAPSLOCK)
    {
        caps_lock = !caps_lock;
        return;
    }

    // Ignore key release (break) codes
    if (scancode & 0x80)
    {
        return;
    }

    char normal = scancode_normal[scancode];
    if (normal == 0)
    {
        return;
    }

    bool shift = left_shift || right_shift;
    char ch;

    if (normal >= 'a' && normal <= 'z')
    {
        ch = (shift ^ caps_lock) ? scancode_shifted[scancode] : normal;
    }
    else
    {
        ch = shift ? scancode_shifted[scancode] : normal;
    }

    buffer_push(ch);
}

void keyboard_init(void)
{
    buffer_head = 0;
    buffer_tail = 0;
    left_shift = false;
    right_shift = false;
    caps_lock = false;
    extended_prefix = false;

    // Drain any stale bytes waiting in the PS/2 output buffer
    while (inb(PS2_STATUS_PORT) & 0x01)
    {
        (void)inb(PS2_DATA_PORT);
    }

    irq_register_handler(1, keyboard_irq_handler);
    pic_unmask_irq(1);
}

bool keyboard_has_char(void)
{
    return buffer_head != buffer_tail;
}

char keyboard_getchar(void)
{
    while (1)
    {
        __asm__ volatile ("cli");
        if (buffer_head != buffer_tail)
        {
            char c = key_buffer[buffer_tail];
            buffer_tail = (uint8_t)((buffer_tail + 1) % KEYBOARD_BUFFER_SIZE);
            __asm__ volatile ("sti");
            return c;
        }
        // On x86, sti takes effect after the following instruction, making sti;hlt atomic
        __asm__ volatile ("sti; hlt");
    }
}

void keyboard_reboot(void)
{
    __asm__ volatile ("cli");

    // Wait until PS/2 controller input buffer is empty
    while (inb(PS2_STATUS_PORT) & 0x02)
    {
    }

    // Send CPU reset command to PS/2 controller
    outb(PS2_STATUS_PORT, 0xFE);

    while (1)
    {
        __asm__ volatile ("hlt");
    }
}
