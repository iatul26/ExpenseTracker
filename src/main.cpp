#include <cstdlib>
#include <iostream>

#include "core/ExpenseTracker.h"
#include "util/Errors.h"

int main(int argc, char** argv) {
    std::string path = "expense_tracker.db";
    if (const char* env = std::getenv("ET_DB_PATH")) path = env;
    if (argc > 1) path = argv[1];
    try {
        et::ExpenseTracker app(path);
        return app.run();
    } catch (const et::AppError& e) {
        std::cerr << "Fatal error: " << e.what() << "\n";
    } catch (const std::exception& e) {
        std::cerr << "Unexpected error: " << e.what() << "\n";
    }
    return 1;
}
