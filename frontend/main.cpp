#include <iostream>
#include <fstream>
#include <string>
#include "AST.h"
#include "../middleend/IRGenerator.h"
#include "../middleend/IRPrinter.h"
#include "../middleend/CFGGenerator.h"
#include "../middleend/CFGPrinter.h"
#include "../middleend/LIRGenerator.h"
#include "../middleend/LIRPrinter.h"
#include "../middleend/LIRGraphPrinter.h"
#include "../middleend/CGenerator.h"
#include "../middleend/LocalOptimizer.h"
#include "../middleend/UnreachableCodeEliminator.h"
#include "../middleend/OptimizeFunc.h"
#include "../middleend/LoopOptimizer.h"
#include "../middleend/InlineOptimizer.h"

extern int yyparse();
extern RootNode* root;

// Функция для экспорта дерева в Graphviz
void generate_dot_file(RootNode* ast_root, const std::string& filename) {
    std::ofstream out(filename);
    if (!out.is_open()) {
        std::cerr << "Error: Could not open " << filename << " for writing.\n";
        return;
    }

    out << "digraph AST {\n";
    out << "  node [shape=box, style=filled, fillcolor=lightgray, fontname=\"Courier\"];\n";
    out << "  edge [fontname=\"Courier\", fontsize=10];\n";

    ast_root->to_dot(out);

    out << "}\n";
    out.close();

    std::cout << "File '" << filename << "' generated successfully!\n";
}

// Главная функция компилятора
int main() {
    std::cout << "Starting parser...\n" << std::endl;

    if (yyparse() == 0 && root != nullptr) {
        // 1. Вывод AST
        std::cout << "Success! Abstract Syntax Tree (AST):\n";
        std::cout << "--------------------------------------\n";
        root->print_tree();

        // 2. Генерация DOT-файла AST
        std::cout << "\n--------------------------------------\n";
        std::cout << "Generating Graphviz DOT file...\n";
        generate_dot_file(root, "ast.dot");

        // 3. Семантический анализ
        try {
            SymbolTable sym_table;

            std::cout << "\n--------------------------------------\n";
            std::cout << "Running semantic analysis (scopes check)...\n";

            root->check_semantics(sym_table);

            std::cout << "SUCCESS: All scopes and types are correct!\n";

        } catch (const std::exception& e) {
            std::cerr << "\nSEMANTIC ERROR: " << e.what() << "\n";
            delete root;
            return 1;
        }

        // 4. Генерация IR
        try {
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating Intermediate Representation (IR)...\n";

            IRGenerator generator;
            IRTranslationUnit ir = generator.generate(*root);

            std::cout << "SUCCESS: IR generation completed!\n";

            // Сохраняем исходный IR до Inline
            IRTranslationUnit ir_before_inline = ir;

            // 5. Inline-оптимизация

            std::cout << "\nIR BEFORE INLINE OPTIMIZATION:\n";
            IRPrinter::print_ir(ir_before_inline);

            // Встраиваем небольшие функции
            InlineOptimizer inline_optimizer(10, 100);
            InlineOptimizationStats inline_stats = inline_optimizer.optimize(ir);

            std::cout << "\nINLINE OPTIMIZATION RESULTS:\n";
            std::cout << "Calls found: " << inline_stats.calls_seen << '\n';
            std::cout << "Calls inlined: " << inline_stats.calls_inlined << '\n';
            std::cout << "Skipped: large function: " << inline_stats.skipped_large_callee << '\n';
            std::cout << "Skipped: caller size limit: " << inline_stats.skipped_caller_limit << '\n';
            std::cout << "Skipped: recursive calls: " << inline_stats.skipped_recursive << '\n';
            std::cout << "Skipped: unknown functions: " << inline_stats.skipped_unknown_function << '\n';
            std::cout << "Skipped: argument count mismatch: " << inline_stats.skipped_argument_count << '\n';
            std::cout << "Operations before: " << inline_stats.operations_before << '\n';
            std::cout << "Operations after: " << inline_stats.operations_after << '\n';

            std::cout << "\nIR AFTER INLINE OPTIMIZATION:\n";
            IRPrinter::print_ir(ir);

            // 6. Генерация CFG до и после Inline
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating Control Flow Graph (CFG)...\n";

            CFGGenerator cfg_generator;

            // Создаём CFG из исходного IR
            CFGTranslationUnit cfg_before_inline = cfg_generator.generate(ir_before_inline);

            std::cout << "\nCFG BEFORE INLINE:\n";
            CFGPrinter::print_cfg(cfg_before_inline);

            // Сохраняем граф до Inline
            CFGPrinter::generate_dot_files(cfg_before_inline, "_inline_bef");
            CFGPrinter::generate_png_files(cfg_before_inline, "_inline_bef");

            // Создаём CFG из IR после Inline
            CFGTranslationUnit cfg = cfg_generator.generate(ir);

            std::cout << "\nCFG AFTER INLINE:\n";
            CFGPrinter::print_cfg(cfg);

            // Сохраняем граф после Inline только при наличии изменений
            if (inline_stats.calls_inlined > 0) {
                CFGPrinter::generate_dot_files(cfg, "_inline_aft");
                CFGPrinter::generate_png_files(cfg, "_inline_aft");
            }

            // 7. Локальные оптимизации
            LocalOptimizer optimizer;
            LocalOptimizationStats stats = optimizer.optimize(cfg);

            std::cout << "\nLOCAL OPTIMIZATION RESULTS:\n";
            std::cout << "Constant propagation: " << stats.constant_propagation << '\n';
            std::cout << "Constant folding: " << stats.constant_folding << '\n';
            std::cout << "Algebraic simplification: " << stats.algebraic_simplification << '\n';
            std::cout << "Dead operations removed: " << stats.dead_code << '\n';
            std::cout << "Optimization iterations: " << stats.iters << '\n';

            std::cout << "\nCFG AFTER LOCAL OPTIMIZATION:\n";
            CFGPrinter::print_cfg(cfg);

            // Сохраняем граф только при наличии изменений
            if (stats.constant_propagation || stats.constant_folding ||
                stats.algebraic_simplification || stats.dead_code) {
                CFGPrinter::generate_dot_files(cfg, "_loc");
                CFGPrinter::generate_png_files(cfg, "_loc");
            }

            // 8. Удаление недостижимого кода
            UnreachableCodeEliminator unreachable_optimizer;
            UnreachableCodeStats unreachable_stats = unreachable_optimizer.optimize(cfg);

            std::cout << "\nUNREACHABLE CODE ELIMINATION RESULTS:\n";
            std::cout << "Constant comparisons folded: " << unreachable_stats.comparisons_folded << '\n';
            std::cout << "Branches simplified: " << unreachable_stats.branches_simplified << '\n';
            std::cout << "Unreachable blocks removed: " << unreachable_stats.blocks_removed << '\n';
            std::cout << "Unreachable operations removed: " << unreachable_stats.operations_removed << '\n';

            std::cout << "\nCFG AFTER UNREACHABLE CODE ELIMINATION:\n";
            CFGPrinter::print_cfg(cfg);

            // Сохраняем граф только при наличии изменений
            if (unreachable_stats.comparisons_folded ||
                unreachable_stats.branches_simplified ||
                unreachable_stats.blocks_removed ||
                unreachable_stats.operations_removed) {
                CFGPrinter::generate_dot_files(cfg, "_unr");
                CFGPrinter::generate_png_files(cfg, "_unr");
            }

            // 9. Анализ графа: RPO, доминаторы и циклы
            std::cout << "\n--------------------------------------\n";
            std::cout << "LOOP ANALYSIS:\n";

            LoopOptimizer loop_optimizer;

            // Анализируем CFG до выноса инвариантов
            LoopAnalysis loop_analysis = loop_optimizer.analyze(cfg);

            LoopOptimizer::print_analysis(loop_analysis);

            std::cout << "\nCFG BEFORE LOOP OPTIMIZATION:\n";
            CFGPrinter::print_cfg(cfg);

            // Выполняем вынос инвариантных операций
            LoopOptimizationStats loop_stats = loop_optimizer.optimize(cfg);

            std::cout << "\nLOOP OPTIMIZATION RESULTS:\n";
            std::cout << "Natural loops found: " << loop_stats.loops_found << '\n';
            std::cout << "Invariant operations moved: " << loop_stats.invariants_moved << '\n';
            std::cout << "Preheaders created: " << loop_stats.preheaders_created << '\n';
            std::cout << "Analysis passes: " << loop_stats.passes << '\n';

            std::cout << "\nCFG AFTER LOOP OPTIMIZATION:\n";
            CFGPrinter::print_cfg(cfg);

            // Сохраняем граф только при наличии изменений
            if (loop_stats.invariants_moved || loop_stats.preheaders_created) {
                CFGPrinter::generate_dot_files(cfg, "_loop_aft");
                CFGPrinter::generate_png_files(cfg, "_loop_aft");
            }

            // Повторно анализируем изменённый CFG
            std::cout << "\nLOOP ANALYSIS AFTER OPTIMIZATION:\n";
            LoopOptimizer::print_analysis(loop_optimizer.analyze(cfg));

            // 10. Генерация LIR
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating Low-Level Intermediate Representation (LIR)...\n";

            LIRGenerator lir_generator;
            LIRTranslationUnit lir = lir_generator.generate(cfg, ir);

            std::cout << "SUCCESS: LIR generation completed!\n";

            LIRPrinter::print_lir(lir);

            // Сохраняем LIR в файл
            LIRPrinter::write_to_file(lir, "program.lir");

            std::cout << "File 'program.lir' generated successfully!\n";

            // Генерируем граф LIR
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating LIR Graph...\n";

            LIRGraphPrinter::generate_graph_files(lir);

            // 11. Генерация C-кода
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating pseudo-assembly C code...\n";

            CGenerator c_generator;
            c_generator.generate(lir, "middleend/generated.c");

            std::cout << "SUCCESS: Pseudo-assembly generation completed!\n";

        } catch (const std::exception& e) {
            std::cerr << "\nIR GENERATION ERROR: " << e.what() << "\n";
            delete root;
            return 1;
        }

        delete root;

    } else {
        std::cout << "Parsing failed." << std::endl;
    }

    return 0;
}