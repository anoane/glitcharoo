.syntax unified
.cpu cortex-m4
.thumb
.text
.global idle_until_reset
.type idle_until_reset, %function
.thumb_func
idle_until_reset:
    nop
    b idle_until_reset
.size idle_until_reset, .-idle_until_reset
