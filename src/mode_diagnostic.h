#pragma once
// Diagnostic Mode module interface (party-only build).
// Interactive button/LED tester + live MIDI clock and I2S audio monitor.

void diag_init();   // Start MIDI UART1 + I2S, blink entry confirmation
void diag_tick();   // Called every loop() iteration — buttons, MIDI, I2S, indicators, 1 s status
void diag_stop();   // Release MIDI UART1 + I2S driver, LEDs off, restore debounce mode
