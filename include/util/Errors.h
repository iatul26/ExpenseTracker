#pragma once
#include <stdexcept>
#include <string>

namespace et {

// Base class for every error the application raises on purpose.
class AppError : public std::runtime_error {
public:
    explicit AppError(const std::string& m) : std::runtime_error(m) {}
};
class ValidationError   : public AppError { public: using AppError::AppError; };   // bad user input
class AuthError         : public AppError { public: using AppError::AppError; };   // not logged in / bad credentials
class NotFoundError     : public AppError { public: using AppError::AppError; };   // missing OR not owned by caller
class BusinessRuleError : public AppError { public: using AppError::AppError; };   // violates a financial rule

class DatabaseError : public AppError {
public:
    explicit DatabaseError(const std::string& m, int code = 0) : AppError(m), code_(code) {}
    int code() const { return code_; }
    bool isConstraintViolation() const { return (code_ & 0xff) == 19; }  // SQLITE_CONSTRAINT
private:
    int code_;
};

}  // namespace et
