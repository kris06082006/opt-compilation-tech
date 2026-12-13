#include "pseudo_asm.h"

// Основной массив из 16 регистров псевдовиртуальной машины
uint64_t r[16] = {0};

// Память, которая используется как стек сгенерированной программы
uint64_t pseudo_stack[PSEUDO_STACK_WORDS] = {0};

// Сохранённые значения виртуальных регистров вызывающих функций
uint64_t pseudo_saved_regs[PSEUDO_MAX_CALL_DEPTH][PSEUDO_VREG_COUNT] = {{0}};

// Сохранённые значения глобальных слотов переполнения
uint64_t pseudo_saved_spills[PSEUDO_MAX_CALL_DEPTH][PSEUDO_MAX_SPILLS] = {{0}};

// Временное сохранение регистра результата при восстановлении слотов переполнения
uint64_t pseudo_saved_returns[PSEUDO_MAX_CALL_DEPTH] = {0};

// Текущая глубина вложенных вызовов функций
size_t pseudo_call_depth = 0;
