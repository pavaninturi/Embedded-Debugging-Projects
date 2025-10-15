#include <stdint.h> // For uint32_t etc.

// It's good practice to avoid redefining standard library elements
// if not strictly necessary, but for bare-metal, this is common.
#define NULL ((void *)0)

//--------------------------------------------------------------------
// ESP32 GPIO and IO MUX Register Definitions
//--------------------------------------------------------------------

// IO MUX Base Address: 0x3FF49000
#define IO_MUX_GPIO2_REG (*(volatile uint32_t *)(0x3FF49000 + 0x40))
#define IO_MUX_GPIO4_REG (*(volatile uint32_t *)(0x3FF49000 + 0x48))
#define IO_MUX_GPIO18_REG (*(volatile uint32_t *)(0x3FF49000 + 0x70))
#define IO_MUX_GPIO19_REG (*(volatile uint32_t *)(0x3FF49000 + 0x74))

// Bitfields for IO_MUX registers
#define FUN_PU (1 << 8) // Pull-up enable
#define FUN_IE (1 << 9) // Input enable
#define MCU_SEL_S 12    // Shift amount for MCU_SEL field
// For most pins on the ESP32, function 2 selects the GPIO matrix.
#define MCU_SEL_GPIO 2 // Select GPIO matrix function
// Mask to clear the MCU_SEL field (bits 12 and 13) before setting.
#define MCU_SEL_MASK (3 << MCU_SEL_S)

// GPIO Base Address: 0x3FF44000
#define GPIO_OUT_W1TS_REG (*(volatile uint32_t *)(0x3FF44000 + 0x0008))    // Set bits to 1
#define GPIO_OUT_W1TC_REG (*(volatile uint32_t *)(0x3FF44000 + 0x000C))    // Clear bits to 0
#define GPIO_ENABLE_W1TS_REG (*(volatile uint32_t *)(0x3FF44000 + 0x0024)) // Set bits to enable output
#define GPIO_IN_REG (*(volatile uint32_t *)(0x3FF44000 + 0x003C))          // Read input states

// Watchdog Timer (WDT) Registers
#define TIMG0_WDTCONFIG0_REG (*(volatile uint32_t *)(0x3FF5F048))
#define TIMG0_WDTWPROTECT_REG (*(volatile uint32_t *)(0x3FF5F064))
#define TIMG1_WDTCONFIG0_REG (*(volatile uint32_t *)(0x3FF60048))
#define TIMG1_WDTWPROTECT_REG (*(volatile uint32_t *)(0x3FF60064))
#define WDT_WKEY_VALUE 0x50D83AA1 // Magic value to unlock WDT registers

// RTC Watchdog Registers
#define RTC_CNTL_WDTCONFIG0_REG (*(volatile uint32_t *)(0x3FF4808C))
#define RTC_CNTL_WDTWPROTECT_REG (*(volatile uint32_t *)(0x3FF480A4))

//--------------------------------------------------------------------
// Hardware and FSM Definitions
//--------------------------------------------------------------------
#define GREEN_LED_PIN 2
#define RED_LED_PIN 4
#define IDTOMON_BUTTON_PIN 18
#define DISTURB_BUTTON_PIN 19

#define BLINK_INTERVAL_MS 250
#define DEBOUNCE_DELAY_MS 50

typedef enum
{
    state_idle,
    state_monitor,
    state_alarm
} State;
typedef enum
{
    event_none,
    idtomon_button_press,
    disturbance_button_press
} Event;
typedef struct
{
    State currentstate;
} FSM;
void action_itom();
void action_mtoi();
void action_mtoa();
void action_atoi(); // Forward declare
typedef struct
{
    State currentstate;
    Event event;
    State nextstate;
    void (*action)(void);
} Transition;

Transition trans_table[] = {
    {state_idle, idtomon_button_press, state_monitor, action_itom},
    {state_monitor, idtomon_button_press, state_idle, action_mtoi},
    {state_monitor, disturbance_button_press, state_alarm, action_mtoa},
    {state_alarm, idtomon_button_press, state_idle, action_atoi}};

// Action stubs (can be expanded later)
void action_itom() {}
void action_mtoi() {}
void action_mtoa() {}
void action_atoi() {}

//--------------------------------------------------------------------
// Bare-metal Functions
//--------------------------------------------------------------------
void busy_delay_ms(uint32_t ms)
{
    for (volatile uint32_t i = 0; i < ms; i++)
    { // 'i' is volatile to prevent optimization
        for (volatile uint32_t j = 0; j < 3000; j++)
        {
        } // 'j' is volatile
    }
}

/**
 * @brief Disables the Task, Interrupt, and RTC Watchdog Timers.
 */
void disable_watchdogs()
{
    // Disable RTC Watchdog
    RTC_CNTL_WDTWPROTECT_REG = WDT_WKEY_VALUE; // Unlock
    RTC_CNTL_WDTCONFIG0_REG = 0;               // Disable all features
    RTC_CNTL_WDTWPROTECT_REG = 0;              // Lock

    // Disable Task Watchdog Timer (TWDT) for TIMG0
    TIMG0_WDTWPROTECT_REG = WDT_WKEY_VALUE; // Unlock
    TIMG0_WDTCONFIG0_REG = 0;               // Disable all features
    TIMG0_WDTWPROTECT_REG = 0;              // Lock

    // Disable Interrupt Watchdog Timer (IWDT) for TIMG1
    TIMG1_WDTWPROTECT_REG = WDT_WKEY_VALUE; // Unlock
    TIMG1_WDTCONFIG0_REG = 0;               // Disable all features
    TIMG1_WDTWPROTECT_REG = 0;              // Lock
}

/**
 * @brief Configures GPIO pins for LEDs and buttons.
 * UPDATED: Uses a safe read-modify-write sequence for IO_MUX registers.
 */
void configure_pins_baremetal()
{
    // Enable output for LED pins
    GPIO_ENABLE_W1TS_REG = (1 << GREEN_LED_PIN) | (1 << RED_LED_PIN);

    // Configure GPIO18 (IDTOMON_BUTTON_PIN)
    // Read the current register value
    uint32_t reg_val_18 = IO_MUX_GPIO18_REG;
    reg_val_18 &= ~MCU_SEL_MASK; // 1. Clear the function select bits
    // 2. Set the desired bits: GPIO function, pull-up, and input enable
    reg_val_18 |= (MCU_SEL_GPIO << MCU_SEL_S) | FUN_PU | FUN_IE;
    IO_MUX_GPIO18_REG = reg_val_18; // 3. Write the new value back

    // Configure GPIO19 (DISTURB_BUTTON_PIN)
    uint32_t reg_val_19 = IO_MUX_GPIO19_REG;
    reg_val_19 &= ~MCU_SEL_MASK;
    reg_val_19 |= (MCU_SEL_GPIO << MCU_SEL_S) | FUN_PU | FUN_IE;
    IO_MUX_GPIO19_REG = reg_val_19;
}

void update_leds_for_state(State current_state)
{
    switch (current_state)
    {
    case state_idle:
        GPIO_OUT_W1TS_REG = (1 << GREEN_LED_PIN); // Green ON
        GPIO_OUT_W1TC_REG = (1 << RED_LED_PIN);   // Red OFF
        break;
    case state_monitor:
        GPIO_OUT_W1TC_REG = (1 << GREEN_LED_PIN); // Green OFF
        GPIO_OUT_W1TS_REG = (1 << RED_LED_PIN);   // Red ON
        break;
    case state_alarm:
        // The main loop handles the blinking red LED.
        // Here, we just ensure the green LED is off.
        GPIO_OUT_W1TC_REG = (1 << GREEN_LED_PIN);
        // The red LED will be on from the previous 'state_monitor' state,
        // which is a good starting point for the blink cycle.
        break;
    }
}

Event get_next_event_baremetal()
{
    static int last_idtomon_state = 1; // Assume buttons are not pressed initially (high due to pull-up)
    static int last_disturb_state = 1;

    uint32_t pin_states = GPIO_IN_REG;
    int current_idtomon_state = (pin_states & (1 << IDTOMON_BUTTON_PIN)) ? 1 : 0;
    int current_disturb_state = (pin_states & (1 << DISTURB_BUTTON_PIN)) ? 1 : 0;
    Event detected_event = event_none;

    // Check for a falling edge (1 -> 0) on the IDTOMON button.
    // NOTE: This check has priority. If both buttons are pressed simultaneously,
    // this one will be detected first.
    if (last_idtomon_state == 1 && current_idtomon_state == 0)
    {
        busy_delay_ms(DEBOUNCE_DELAY_MS);
        // Re-check the pin after the debounce delay
        if (!(GPIO_IN_REG & (1 << IDTOMON_BUTTON_PIN)))
        {
            detected_event = idtomon_button_press;
        }
    }
    else if (last_disturb_state == 1 && current_disturb_state == 0)
    {
        busy_delay_ms(DEBOUNCE_DELAY_MS);
        if (!(GPIO_IN_REG & (1 << DISTURB_BUTTON_PIN)))
        {
            detected_event = disturbance_button_press;
        }
    }

    last_idtomon_state = current_idtomon_state;
    last_disturb_state = current_disturb_state;
    return detected_event;
}

//--------------------------------------------------------------------
// Main Application - The "Superloop"
//--------------------------------------------------------------------
void app_main(void)
{
    disable_watchdogs();
    configure_pins_baremetal();

    // Add a small delay after pin configuration to allow pull-ups to stabilize.
    busy_delay_ms(10);

    FSM security_system;
    security_system.currentstate = state_idle;
    update_leds_for_state(security_system.currentstate);

    // This call initializes the static 'last_..._state' variables inside the function,
    // preventing a phantom press on the first loop iteration if a button is held
    // down during boot.
    get_next_event_baremetal();

    int red_led_state = 0; // Used for toggling in alarm state

    while (1)
    {
        Event event = get_next_event_baremetal();

        if (event != event_none)
        {
            int num_transitions = sizeof(trans_table) / sizeof(Transition);
            for (int i = 0; i < num_transitions; i++)
            {
                if (trans_table[i].currentstate == security_system.currentstate && trans_table[i].event == event)
                {
                    if (trans_table[i].action != NULL)
                    {
                        trans_table[i].action();
                    }
                    security_system.currentstate = trans_table[i].nextstate;
                    update_leds_for_state(security_system.currentstate);
                    break; // Transition found, exit the for loop
                }
            }
        }

        // Handle state-specific continuous actions (like blinking)
        if (security_system.currentstate == state_alarm)
        {
            red_led_state = !red_led_state; // Toggle the state
            if (red_led_state)
            {
                GPIO_OUT_W1TS_REG = (1 << RED_LED_PIN); // Turn ON
            }
            else
            {
                GPIO_OUT_W1TC_REG = (1 << RED_LED_PIN); // Turn OFF
            }
            busy_delay_ms(BLINK_INTERVAL_MS);
        }
        else
        {
            // A short delay in non-blinking states to prevent the CPU from
            // spinning at maximum speed, which is good practice.
            busy_delay_ms(10);
        }
    }
}