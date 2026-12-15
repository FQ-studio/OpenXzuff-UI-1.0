#include "art/dex/execution.h"
#include <new>
#include <vector>

namespace art::dex {
MethodExecution execute_method(const DexFile& dex,
                               std::uint32_t class_def_index,
                               std::uint32_t method_index,
                               std::span<const std::int32_t> arguments,
                               std::size_t step_limit) noexcept {
    MethodExecution out{};
    if(verify_integrity(dex.bytes())!=IntegrityError::None) {
        out.error=PipelineError::IntegrityFailure;
        return out;
    }
    Header validated_header{};
    if(validate(dex.bytes(),validated_header)!=ParseError::None) {
        out.error=PipelineError::InvalidDex;
        return out;
    }
    if(validate_map_list(dex.bytes(),validated_header)!=MapListError::None) {
        out.error=PipelineError::MapListFailure;
        return out;
    }
    const DexFile validated_dex(dex.bytes(),validated_header);
    CodeItemView item{};
    if(!validated_dex.method_code(class_def_index,method_index,item)) {
        out.error=PipelineError::InvalidMethod;
        return out;
    }
    if(arguments.size()!=item.ins_size) {
        out.error=PipelineError::ArgumentCountMismatch;
        return out;
    }
    if(item.insns_size>item.instruction_bytes.size()/2U) {
        out.error=PipelineError::InvalidMethod;
        return out;
    }
    try {
        std::vector<std::uint16_t> units;
        units.reserve(item.insns_size);
        for(std::size_t i=0;i<item.insns_size;++i) {
            const std::size_t offset=i*2U;
            const auto lo=item.instruction_bytes[offset];
            const auto hi=item.instruction_bytes[offset+1U];
            units.push_back(static_cast<std::uint16_t>(
                static_cast<std::uint16_t>(lo) |
                (static_cast<std::uint16_t>(hi)<<8U)));
        }
        out.verification=verify(units,item.registers_size,item.ins_size);
        if(!out.verification) {
            out.error=PipelineError::VerificationFailed;
            return out;
        }
        out.execution=execute(units,item.registers_size,arguments,step_limit);
        if(!out.execution) {
            out.error=PipelineError::InterpreterFailed;
            return out;
        }
        return out;
    } catch(const std::bad_alloc&) {
        out.error=PipelineError::OutOfMemory;
        return out;
    } catch(...) {
        out.error=PipelineError::InvalidMethod;
        return out;
    }
}
} // namespace art::dex
