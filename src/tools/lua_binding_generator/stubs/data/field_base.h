// field_base.h  (STUB for binding generator parsing)
#ifndef FIELD_BASE_H
#define FIELD_BASE_H

#include "std_stub.h"

struct FieldBase {
    std::string name;
    virtual ~FieldBase() = default;
    virtual void notifyChanged() {}
};

#endif // FIELD_BASE_H
