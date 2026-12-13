#ifndef PSEUDO_ASM_H
#define PSEUDO_ASM_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/types.h>
#include <sys/stat.h>

// 16 виртуальных регистров по 64 бита
extern uint64_t r[16];

// Служебные регистры и ограничения псевдовиртуальной машины
#define PSEUDO_SP 14
#define PSEUDO_BP 15
#define PSEUDO_FIRST_VREG 2
#define PSEUDO_VREG_COUNT 12
#define PSEUDO_STACK_WORDS 65536
#define PSEUDO_MAX_CALL_DEPTH 256
#define PSEUDO_MAX_SPILLS 256

// Память стека и данные для сохранения регистров при вызовах
extern uint64_t pseudo_stack[PSEUDO_STACK_WORDS];
extern uint64_t pseudo_saved_regs[PSEUDO_MAX_CALL_DEPTH][PSEUDO_VREG_COUNT];
extern uint64_t pseudo_saved_spills[PSEUDO_MAX_CALL_DEPTH][PSEUDO_MAX_SPILLS];
extern uint64_t pseudo_saved_returns[PSEUDO_MAX_CALL_DEPTH];
extern size_t pseudo_call_depth;

typedef void (*PseudoFunction)(void);

// Инициализирует стек перед запуском сгенерированной программы
static inline void ps_init(void) {
    r[PSEUDO_SP] = (uint64_t)(uintptr_t)(pseudo_stack + PSEUDO_STACK_WORDS);
    r[PSEUDO_BP] = 0;
    pseudo_call_depth = 0;
}

// Сохраняет виртуальные регистры вызывающей функции
static inline void ps_save_registers(void) {
    if (pseudo_call_depth >= PSEUDO_MAX_CALL_DEPTH) {
        abort();
    }

    for (size_t i = 0; i < PSEUDO_VREG_COUNT; ++i) {
        pseudo_saved_regs[pseudo_call_depth][i] = r[PSEUDO_FIRST_VREG + i];
    }

    ++pseudo_call_depth;
}

// Восстанавливает виртуальные регистры после возврата из функции
static inline void ps_restore_registers(void) {
    if (pseudo_call_depth == 0) {
        abort();
    }

    --pseudo_call_depth;

    for (size_t i = 0; i < PSEUDO_VREG_COUNT; ++i) {
        r[PSEUDO_FIRST_VREG + i] = pseudo_saved_regs[pseudo_call_depth][i];
    }
}

// Перемещение значений

// Копирует значение из одного регистра в другой
#define MOV(dst, src) (r[dst] = r[src])

// Записывает значение в регистр из глобальной константы или непосредственного числа
#define MOVI(dst, value) (r[dst] = (uint64_t)(value))


// Арифметические операции

// Складывает два регистра
#define ADD(dst, left, right) (r[dst] = r[left] + r[right])

// Вычитает второй регистр из первого
#define SUB(dst, left, right) (r[dst] = r[left] - r[right])

// Умножает два регистра
#define MUL(dst, left, right) (r[dst] = r[left] * r[right])

// Делит первый регистр на второй
#define DIV(dst, left, right) (r[dst] = (uint64_t)((int64_t)r[left] / (int64_t)r[right]))

// Вычисляет остаток от деления
#define MOD(dst, left, right) (r[dst] = (uint64_t)((int64_t)r[left] % (int64_t)r[right]))

// Меняет знак числа
#define NEG(dst, src) (r[dst] = (uint64_t)(-(int64_t)r[src]))

// Выполняет побитовое И
#define AND(dst, left, right) (r[dst] = r[left] & r[right])

// Выполняет побитовое ИЛИ
#define OR(dst, left, right) (r[dst] = r[left] | r[right])

// Выполняет побитовое исключающее ИЛИ
#define XOR(dst, left, right) (r[dst] = r[left] ^ r[right])

// Выполняет побитовое НЕ
#define NOT(dst, src) (r[dst] = ~r[src])


// Операции сравнения

// Проверяет равенство
#define CMP_EQ(dst, left, right) (r[dst] = (r[left] == r[right]))

// Проверяет неравенство
#define CMP_NE(dst, left, right) (r[dst] = (r[left] != r[right]))

// Проверяет меньше
#define CMP_LT(dst, left, right) (r[dst] = ((int64_t)r[left] < (int64_t)r[right]))

// Проверяет меньше или равно
#define CMP_LE(dst, left, right) (r[dst] = ((int64_t)r[left] <= (int64_t)r[right]))

// Проверяет больше
#define CMP_GT(dst, left, right) (r[dst] = ((int64_t)r[left] > (int64_t)r[right]))

// Проверяет больше или равно
#define CMP_GE(dst, left, right) (r[dst] = ((int64_t)r[left] >= (int64_t)r[right]))


// Преобразования типов

// Приводит значение к знаковому 32-битному типу
#define CAST32(dst, src) (r[dst] = (uint64_t)(int64_t)(int32_t)r[src])

// Приводит значение к знаковому 8-битному типу
#define CAST8(dst, src) (r[dst] = (uint64_t)(int64_t)(int8_t)r[src])

// Приводит значение к логическому типу
#define CAST_BOOL(dst, src) (r[dst] = (r[src] != 0))


// Переходы и метки

// Объявляет метку
#define LABEL(name) name:

// Выполняет безусловный переход
#define JMP(label) do { goto label; } while (0)

// Выполняет переход, если значение равно нулю
#define JZ(reg, label) do { if (r[reg] == 0) goto label; } while (0)

// Выполняет переход, если значение не равно нулю
#define JNZ(reg, label) do { if (r[reg] != 0) goto label; } while (0)

// Выполняет переход в зависимости от условия
#define BRANCH(cond, true_label, false_label) \
    do { \
        if (r[cond] != 0) goto true_label; \
        goto false_label; \
    } while (0)


// Работа с адресами и памятью

// Записывает адрес глобального объекта или функции в регистр
#define LEA(dst, symbol) (r[dst] = (uint64_t)(uintptr_t)&(symbol))

// Загружает 64-битное значение из памяти
#define LOAD(dst, addr) (r[dst] = *(uint64_t *)(uintptr_t)r[addr])

// Записывает 64-битное значение в память
#define STORE(addr, src) (*(uint64_t *)(uintptr_t)r[addr] = r[src])

// Загружает знаковое 32-битное значение
#define LOAD32(dst, addr) (r[dst] = (uint64_t)(int64_t)(*(int32_t *)(uintptr_t)r[addr]))

// Записывает 32-битное значение в память
#define STORE32(addr, src) (*(int32_t *)(uintptr_t)r[addr] = (int32_t)r[src])

// Загружает знаковое 8-битное значение
#define LOAD8(dst, addr) (r[dst] = (uint64_t)(int64_t)(*(int8_t *)(uintptr_t)r[addr]))

// Записывает 8-битное значение в память
#define STORE8(addr, src) (*(int8_t *)(uintptr_t)r[addr] = (int8_t)r[src])


// Работа с псевдостеком

// Сохраняет значение регистра на псевдостеке
#define PUSH(reg) \
    do { \
        r[PSEUDO_SP] -= sizeof(uint64_t); \
        STORE(PSEUDO_SP, reg); \
    } while (0)

// Загружает значение с псевдостека в регистр
#define POP(reg) \
    do { \
        LOAD(reg, PSEUDO_SP); \
        r[PSEUDO_SP] += sizeof(uint64_t); \
    } while (0)

// Завершает текущую сгенерированную функцию
#define RET() do { return; } while (0)

// Сохраняет значения глобальных слотов переполнения перед вызовом функции
#define SAVE_SPILLS(array, count) \
    do { \
        if ((count) > PSEUDO_MAX_SPILLS || pseudo_call_depth >= PSEUDO_MAX_CALL_DEPTH) abort(); \
        for (size_t pseudo_i = 0; pseudo_i < (count); ++pseudo_i) { \
            LEA(1, (array)[pseudo_i]); \
            LOAD(0, 1); \
            LEA(1, pseudo_saved_spills[pseudo_call_depth][pseudo_i]); \
            STORE(1, 0); \
        } \
    } while (0)

// Восстанавливает значения глобальных слотов переполнения после вызова функции
#define RESTORE_SPILLS(array, count) \
    do { \
        if ((count) > PSEUDO_MAX_SPILLS || pseudo_call_depth >= PSEUDO_MAX_CALL_DEPTH) abort(); \
        for (size_t pseudo_i = 0; pseudo_i < (count); ++pseudo_i) { \
            LEA(1, pseudo_saved_spills[pseudo_call_depth][pseudo_i]); \
            LOAD(0, 1); \
            LEA(1, (array)[pseudo_i]); \
            STORE(1, 0); \
        } \
    } while (0)

// Сохраняет значение регистра результата на время восстановления слотов переполнения
#define SAVE_RETURN() \
    do { \
        LEA(1, pseudo_saved_returns[pseudo_call_depth]); \
        STORE(1, 0); \
    } while (0)

// Восстанавливает значение регистра результата после восстановления слотов переполнения
#define RESTORE_RETURN() \
    do { \
        LEA(1, pseudo_saved_returns[pseudo_call_depth]); \
        LOAD(0, 1); \
    } while (0)


// Вызовы функций

// Вызывает функцию без обычных аргументов C и сохраняет регистры вызывающей функции
#define CALL(name) \
    do { \
        ps_save_registers(); \
        PUSH(0); \
        name(); \
        POP(1); \
        ps_restore_registers(); \
    } while (0)

// Вызывает функцию по адресу, который хранится в регистре
#define CALLR(reg) \
    do { \
        PseudoFunction pseudo_function = (PseudoFunction)(uintptr_t)r[reg]; \
        ps_save_registers(); \
        PUSH(0); \
        pseudo_function(); \
        POP(1); \
        ps_restore_registers(); \
    } while (0)


// Обёртки над системными вызовами и функциями

// Открывает файл
static inline int64_t ps_open(const char *path, int flags, mode_t mode) {
    return (int64_t)open(path, flags, mode);
}

// Читает данные из файла
static inline int64_t ps_read(int fd, void *buf, size_t size) {
    return (int64_t)read(fd, buf, size);
}

// Записывает данные в файл
static inline int64_t ps_write(int fd, const void *buf, size_t size) {
    return (int64_t)write(fd, buf, size);
}

// Закрывает файл
static inline int ps_close(int fd) {
    return close(fd);
}

// Выделяет динамическую память
static inline void *ps_malloc(size_t size) {
    return malloc(size);
}

// Освобождает динамическую память
static inline void ps_free(void *ptr) {
    free(ptr);
}


// Макросы для системных вызовов и работы с памятью

// Открывает файл и записывает файловый дескриптор в регистр
#define OPEN(dst, path, flags, mode) \
    (r[dst] = (uint64_t)ps_open((const char *)(uintptr_t)r[path], (int)r[flags], (mode_t)r[mode]))

// Читает данные и записывает количество прочитанных байтов в регистр
#define READ(dst, fd, buf, size) \
    (r[dst] = (uint64_t)ps_read((int)r[fd], (void *)(uintptr_t)r[buf], (size_t)r[size]))

// Записывает данные и сохраняет количество записанных байтов в регистр
#define WRITE(dst, fd, buf, size) \
    (r[dst] = (uint64_t)ps_write((int)r[fd], (const void *)(uintptr_t)r[buf], (size_t)r[size]))

// Закрывает файл и записывает результат в регистр
#define CLOSE(dst, fd) \
    (r[dst] = (uint64_t)ps_close((int)r[fd]))

// Выделяет память и записывает её адрес в регистр
#define MALLOC(dst, size) \
    (r[dst] = (uint64_t)(uintptr_t)ps_malloc((size_t)r[size]))

// Освобождает память по адресу из регистра
#define FREE(reg) \
    do { ps_free((void *)(uintptr_t)r[reg]); } while (0)


// Обёртка над main

// Создаёт стандартную точку входа, передаёт argc и argv через регистры и запускает LIR main
#define PSEUDO_MAIN(func) \
    int main(int argc, char **argv) { \
        r[0] = (uint64_t)(int64_t)argc; \
        r[1] = (uint64_t)(uintptr_t)argv; \
        ps_init(); \
        PUSH(1); \
        PUSH(0); \
        CALL(func); \
        POP(1); \
        POP(1); \
        return (int)(int64_t)r[0]; \
    }

#endif
