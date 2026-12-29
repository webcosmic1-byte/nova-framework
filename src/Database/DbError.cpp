// ============================================================
//  nova::DbError — implementation
// ============================================================

#include <nova/Database/DbError.hpp>

namespace nova {

DbError::DbError(const std::string& message, int code, const std::string& sql)
    : std::runtime_error(message), code_(code), sql_(sql)
{
}

int DbError::code() const noexcept { return code_; }

const std::string& DbError::sql() const noexcept { return sql_; }

} // namespace nova
