#include <iostream>
#include "AST.h"

extern int yyparse();
extern RootNode* root;

int main() {
    std::cout << "Starting parser...\n" << std::endl;
    
    if (yyparse() == 0 && root != nullptr) {
        std::cout << "Success! Abstract Syntax Tree (AST):\n";
        std::cout << "--------------------------------------\n";
        root->print_tree();
        delete root; 
    } else {
        std::cout << "Parsing failed." << std::endl;
    }
    
    return 0;
}