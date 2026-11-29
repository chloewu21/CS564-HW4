#pragma once

#include <ostream>
#include <stdexcept>
#include <string>
#include <string_view>

namespace minirel {

// Status codes returned by the database engine.
enum class Status {
  Ok,

  // File errors
  BadFilePtr, // file pointer is null
  BadFile, // file path is empty or otherwise invalid
  FileExists, // file already exists when trying to create it
  UnixError, // some other error from the underlying OS
  BadPageNo, // page number is invalid (e.g., 0 or negative)
  BadColumnNo, // column number is invalid (e.g., negative or past the last column)

  // Buffer manager errors
  PageNotFound,    // (file, page_no) is not resident in the buffer pool
  BufferExceeded,  // every frame is pinned; nothing can be evicted
  PageNotPinned,   // unpin requested on a page whose pin count is already 0
  PagePinned,      // operation requires the page to be unpinned

  // Catalog and table errors
  TableExists,      // a table with this name already exists
  TableNotFound,    // no table with this name exists
  InvalidArgument,  // e.g., rows that do not match the table's schema

  // Query errors
  ParseError,      // the SQL string is not valid SQL
  BindError,       // the query refers to something that does not exist, or has a type error
  NotSupported,    // valid SQL that this engine does not support
  DivisionByZero,  // integer division (or modulo) by zero while evaluating an expression
  InvalidBatch,    // an executor produced a batch that breaks the executor contract
  NotImplemented,  // returned by code you have not written yet
};

std::string_view to_string(Status status);

std::ostream& operator<<(std::ostream& os, Status status);

/**
 * @brief Exception thrown by the SQL front end (binder and optimizer) and by
 * expression evaluation. It carries a status code and a human-readable
 * message. Database::execute catches it and reports both to the caller, so
 * your executors do not need to have exception handling.
 */
class QueryError : public std::runtime_error {
 public:
  QueryError(Status status, const std::string& message)
      : std::runtime_error(message), status_(status) {}

  Status status() const { return status_; }

 private:
  Status status_;
};

}  // namespace minirel
