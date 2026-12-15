#include "../../shared/core/ModuleGraphValidation.h"

namespace {
using namespace ModuleGraph;
constexpr bool selfTest() {
    constexpr Edge required[] = {{2,false}};
    constexpr Edge optional[] = {{2,true}};
    constexpr Edge back[] = {{1,false}};
    const Node missing[] = {{1,true,required,1},{2,false,nullptr,0}};
    const Node valid[] = {{1,true,required,1},{2,true,nullptr,0}};
    const Node absentOptional[] = {{1,true,optional,1},{2,false,nullptr,0}};
    const Node cycle[] = {{1,true,optional,1},{2,true,back,1}};
    const Node duplicate[] = {{1,true,nullptr,0},{1,true,nullptr,0}};
    const Node invalid[] = {{0,true,nullptr,0}};
    return validate(missing,3).error == Error::MissingRequired &&
           validate(valid,3).error == Error::None &&
           validate(absentOptional,3).error == Error::None &&
           validate(cycle,3).error == Error::Cycle &&
           validate(duplicate,3).error == Error::DuplicateId &&
           validate(invalid,3).error == Error::InvalidId;
}
static_assert(selfTest(), "module graph regression");
}
