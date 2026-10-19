#include <iostream>
#include <fstream>
#include <string>
#include "AST.h"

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
            return 1; // Завершаем программу с ошибкой, если семантика не прошла
        }
        // ---------------------------------------------------------
     
        
        delete root; 
    } else {
        std::cout << "Parsing failed." << std::endl;
    }
    
    return 0;
}