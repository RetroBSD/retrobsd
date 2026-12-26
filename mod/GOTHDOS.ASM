
;
; GothBSD/DOS
; (GothDOS/DOS with GothicSys)
;
; Version: 0.2.0
; Target: 8086 real mode / MS-DOS 2.0+
; Assembler: NASM
; Output: GOTHDOS.SYS
;
; Copyright (c) 2026


BITS 16
ORG 0

; ------------------------------------------------------------
; CONSTANTS
; ------------------------------------------------------------

DOS_INT          equ 21h
GOTHDOS_INT      equ 2Fh
GOTHDOS_API      equ 0D7h
GOTHDOS_SIGNATURE equ 4754h

; ------------------------------------------------------------
; DEVICE HEADER
; ------------------------------------------------------------

device_header:
    dd 0FFFFFFFFh
    dw 08000h              ; Character device
    dw strategy
    dw interrupt
    db 'GOTHDOS$'

; ------------------------------------------------------------
; DRIVER STATE
; ------------------------------------------------------------

request_offset:
    dw 0

request_segment:
    dw 0

old_int2f:
    dw 0, 0

api_flags:
    dw 0

; ------------------------------------------------------------
; STRATEGY
; ES:BX = DOS request packet
; ------------------------------------------------------------

strategy:
    push ax

    mov ax, es
    mov [cs:request_segment], ax
    mov [cs:request_offset], bx

    pop ax
    retf

; ------------------------------------------------------------
; DEVICE INTERRUPT
; ------------------------------------------------------------

interrupt:
    push ax
    push bx
    push ds
    push es

    mov ax, [cs:request_segment]
    mov es, ax

    mov bx, [cs:request_offset]

    mov ax, cs
    mov ds, ax

    mov al, [es:bx+2]

    cmp al, 00h
    je driver_init

    ; Unsupported device request.
    mov word [es:bx+3], 8103h

    jmp device_exit

; ------------------------------------------------------------
; INITIALIZATION
; ------------------------------------------------------------

driver_init:

    ; Install INT 2Fh handler.
    ; Save the previous interrupt vector.

    pushf
    cli

    xor ax, ax
    mov ds, ax

    mov ax, [0x00BC]
    mov [cs:old_int2f], ax

    mov ax, [0x00BE]
    mov [cs:old_int2f+2], ax

    mov word [0x00BC], int2f_handler

    mov ax, cs
    mov [0x00BE], ax

    popf

    ; Return resident end address.

    mov word [es:bx+0Eh], resident_end

    mov ax, cs
    mov word [es:bx+10h], ax

    ; Initialization successful.

    mov word [es:bx+3], 0100h

device_exit:
    pop es
    pop ds
    pop bx
    pop ax
    retf

; ============================================================
; GOTHDOS API
;
; INT 2Fh
; AH = D7h
; AL = operation
; ============================================================

int2f_handler:

    cmp ah, GOTHDOS_API
    jne chain_int2f

    cmp al, 00h
    je api_detect

    cmp al, 01h
    je api_open

    cmp al, 02h
    je api_close

    cmp al, 03h
    je api_read

    cmp al, 04h
    je api_write

    cmp al, 05h
    je api_unlink

    cmp al, 06h
    je api_rename

    jmp api_invalid

; ------------------------------------------------------------
; DETECT
;
; Returns:
; AX = 4754h
; CF = 0
; ------------------------------------------------------------

api_detect:
    mov ax, GOTHDOS_SIGNATURE
    clc
    jmp api_finish

; ------------------------------------------------------------
; OPEN
;
; Input:
; DS:DX = filename
; BL    = access mode
;
; Output:
; AX    = DOS file handle
; CF    = DOS result
; ------------------------------------------------------------

api_open:
    mov ah, 3Dh
    mov al, bl
    int DOS_INT

    jmp api_finish

; ------------------------------------------------------------
; CLOSE
;
; Input:
; BX = file handle
; ------------------------------------------------------------

api_close:
    mov ah, 3Eh
    int DOS_INT

    jmp api_finish

; ------------------------------------------------------------
; READ
;
; Input:
; BX    = file handle
; CX    = byte count
; DS:DX = destination buffer
;
; Output:
; AX = bytes read
; ------------------------------------------------------------

api_read:
    mov ah, 3Fh
    int DOS_INT

    jmp api_finish

; ------------------------------------------------------------
; WRITE
;
; Input:
; BX    = file handle
; CX    = byte count
; DS:DX = source buffer
;
; Output:
; AX = bytes written
; ------------------------------------------------------------

api_write:
    mov ah, 40h
    int DOS_INT

    jmp api_finish

; ------------------------------------------------------------
; UNLINK
;
; Input:
; DS:DX = filename
; ------------------------------------------------------------

api_unlink:
    mov ah, 41h
    int DOS_INT

    jmp api_finish

; ------------------------------------------------------------
; RENAME
;
; Input:
; DS:DX = old filename
; ES:DI = new filename
; ------------------------------------------------------------

api_rename:
    mov ah, 56h
    int DOS_INT

    jmp api_finish

; ------------------------------------------------------------
; INVALID API FUNCTION
;
; AX = 0001h
; CF = 1
; ------------------------------------------------------------

api_invalid:
    mov ax, 0001h
    stc

; ------------------------------------------------------------
; RETURN
;
; Copy the resulting flags into the original INT 2Fh
; interrupt frame so that DOS carry/error status reaches
; the API caller.
; ------------------------------------------------------------

api_finish:

    pushf
    pop word [cs:api_flags]

    push bp
    mov bp, sp

    mov ax, [cs:api_flags]
    mov [ss:bp+6], ax

    pop bp
    iret

; ------------------------------------------------------------
; CHAIN PREVIOUS INT 2Fh HANDLER
; ------------------------------------------------------------

chain_int2f:
    jmp far [cs:old_int2f]

; ------------------------------------------------------------
; END OF RESIDENT IMAGE
; ------------------------------------------------------------

resident_end:

