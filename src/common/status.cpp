#include "common/status.h"

namespace minirel {

std::string_view to_string(Status status) {
  switch (status) {
    case Status::Ok:              return "no error";
    case Status::BadFilePtr:      return "bad file pointer";
    case Status::BadFile:         return "bad filename";
    case Status::FileExists:      return "file exists already";
    case Status::UnixError:       return "Unix error";
    case Status::BadPageNo:       return "bad page number";
    case Status::BadColumnNo:     return "bad column number";
    case Status::PageNotFound:    return "page not in buffer pool";
    case Status::BufferExceeded:  return "buffer pool full";
    case Status::PageNotPinned:   return "page not pinned";
    case Status::PagePinned:      return "page still pinned";
    case Status::TableExists:     return "table exists already";
    case Status::TableNotFound:   return "table not found";
    case Status::InvalidArgument: return "invalid argument";
    case Status::ParseError:      return "parse error";
    case Status::BindError:       return "bind error";
    case Status::NotSupported:    return "not supported";
    case Status::DivisionByZero:  return "division by zero";
    case Status::InvalidBatch:    return "invalid batch";
    case Status::NotImplemented:  return "not implemented";
  }
  return "unknown status";
}

std::ostream& operator<<(std::ostream& os, Status status) {
  return os << to_string(status);
}

}  // namespace minirel
