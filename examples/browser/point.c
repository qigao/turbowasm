#include <cmeta/invoke_decl.h>
#include <cmeta/struct.h>
#include <math.h>
#include <stdint.h>

cmeta_struct(point,
    cmeta_field(double, x)
    cmeta_field(double, y));

FunctionInvokeDecl(value, double, point_norm,
    (double, x, CMETA_PARAM_IN), (double, y, CMETA_PARAM_IN));

double point_norm(double x, double y)
{
    point value = {.x = x, .y = y};
    return hypot(value.x, value.y);
}

int32_t point_field_size(uint32_t index)
{
    const cmeta_field_desc *field = cmeta_struct_field(StructMeta(point), index);
    return field ? (int32_t)field->size : -1;
}

double point_length(double x, double y)
{
    double length;
    void *args[] = {&x, &y};
    return FunctionInvoke(point_norm)(&length, args, 2) ? length : NAN;
}
