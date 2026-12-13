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
   // dot -Tpng ast.dot -o ast.png
}

int main() {
    std::cout << "Starting parser...\n" << std::endl;
    
    if (yyparse() == 0 && root != nullptr) {
        // 1. Вывод в консоль
        std::cout << "Success! Abstract Syntax Tree (AST):\n";
        std::cout << "--------------------------------------\n";
        root->print_tree();
   
        // 2. Генерация файла
        std::cout << "\n--------------------------------------\n";
        std::cout << "Generating Graphviz DOT file...\n";
        generate_dot_file(root, "ast.dot");

        //---------------------------------------------------------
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
        // ---------------------------------------------------------

        // 3. Генерация IR
        try {
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating Intermediate Representation (IR)...\n";

            // Создаём генератор
            IRGenerator generator;

            // Преобразуем AST в IR
            IRTranslationUnit ir = generator.generate(*root);

            std::cout << "SUCCESS: IR generation completed!\n";

            // Выводим линейное промежуточное представление
            IRPrinter::print_ir(ir);

            // 4. Генерация CFG
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating Control Flow Graph (CFG)...\n";

            // Создаём генератор CFG
            CFGGenerator cfg_generator;

            // Преобразуем IR в CFG
            CFGTranslationUnit cfg = cfg_generator.generate(ir);

            // 7. Оптимизации
            std::cout << "SUCCESS: CFG generation completed!\n";

            std::cout << "\nCFG BEFORE OPTIMIZATION:\n";
            CFGPrinter::print_cfg(cfg);

            // Сохраняем CFG до оптимизации
            CFGPrinter::generate_dot_files(cfg, "_bef");
            CFGPrinter::generate_png_files(cfg, "_bef");


            // Запускаем локальные оптимизации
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

            // Сохраняем CFG после локальных оптимизаций
            CFGPrinter::generate_dot_files(cfg, "_loc");
            CFGPrinter::generate_png_files(cfg, "_loc");


            // Запускаем удаление недостижимого кода
            UnreachableCodeEliminator unreachable_optimizer;
            UnreachableCodeStats unreachable_stats = unreachable_optimizer.optimize(cfg);

            std::cout << "\nUNREACHABLE CODE ELIMINATION RESULTS:\n";
            std::cout << "Constant comparisons folded: " << unreachable_stats.comparisons_folded << '\n';
            std::cout << "Branches simplified: " << unreachable_stats.branches_simplified << '\n';
            std::cout << "Unreachable blocks removed: " << unreachable_stats.blocks_removed << '\n';
            std::cout << "Unreachable operations removed: " << unreachable_stats.operations_removed << '\n';

            std::cout << "\nCFG AFTER UNREACHABLE CODE ELIMINATION:\n";
            CFGPrinter::print_cfg(cfg);

            // Сохраняем CFG после удаления недостижимого кода
            CFGPrinter::generate_dot_files(cfg, "_unr");
            CFGPrinter::generate_png_files(cfg, "_unr");


            // 5. Генерация LIR
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating Low-Level Intermediate Representation (LIR)...\n";

            // Создаём генератор LIR
            LIRGenerator lir_generator;

            // Преобразуем CFG и IR в LIR
            LIRTranslationUnit lir = lir_generator.generate(cfg, ir);

            std::cout << "SUCCESS: LIR generation completed!\n";

            // Выводим низкоуровневое представление
            LIRPrinter::print_lir(lir);

            // Сохраняем LIR в файл
            LIRPrinter::write_to_file(lir, "program.lir");

            std::cout << "File 'program.lir' generated successfully!\n";

            // Генерируем граф LIR
            std::cout << "\n--------------------------------------\n";
            std::cout << "Generating LIR Graph...\n";

            LIRGraphPrinter::generate_graph_files(lir);

            // 6. Генерируем C-код с использованием псевдоассемблера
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