#include "models/Budget.h"

namespace et {

std::string BudgetStatus::label() const {
    if (!categoryName.empty() && !accountName.empty()) return categoryName + " @ " + accountName;
    if (!categoryName.empty()) return categoryName;
    if (!accountName.empty()) return "Overall @ " + accountName;
    return "Overall";
}

std::string BudgetStatus::message() const {
    switch (level) {
        case BudgetLevel::Normal: return "On track";
        case BudgetLevel::Halfway: return "Normal progress (50%+ used)";
        case BudgetLevel::Warning: return "WARNING: 80%+ used";
        case BudgetLevel::Reached: return "Budget reached (100%)";
        default: return "EXCEEDED";
    }
}

}  // namespace et
