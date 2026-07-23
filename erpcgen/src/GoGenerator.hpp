/*
 * Copyright 2026 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#ifndef _EMBEDDED_RPC__GOGENERATOR_H_
#define _EMBEDDED_RPC__GOGENERATOR_H_

#include "Generator.hpp"
#include "cpptempl.hpp"

#include <set>
#include <string>

namespace erpcgen {

class GoGenerator : public Generator
{
public:
    explicit GoGenerator(InterfaceDefinition *def);
    virtual ~GoGenerator() {}

    virtual void generate() override;

protected:
    void generateOutputFiles(const std::string &fileNameExtension) override;
    cpptempl::data_map makeGroupSymbolsTemplateData(Group *group) override;
    cpptempl::data_map getFunctionTemplateData(Group *group, Function *fn) override;
    cpptempl::data_map getFunctionTypeTemplateData(Group *group, FunctionType *fn) override;
    void setTemplateComments(Symbol *symbol, cpptempl::data_map &symbolInfo) override;
    std::string getFunctionPrototype(Group *group, FunctionBase *fn, const std::string &interfaceName = "",
                                     const std::string &name = "", bool insideInterfaceCall = false) override;

private:
    void makeConstTemplateData();
    void makeEnumsTemplateData();
    void setStructMembersTemplateData(StructType *structType, cpptempl::data_map &structInfo);
    std::string buildEncodeForType(DataType *t, const std::string &expr, int depth);
    std::string buildDecodeForType(DataType *t, const std::string &expr, int depth);
    std::string indent(int depth);
    std::string getGoTypeName(DataType *t);
    std::string toExportedName(const std::string &name);
    std::string toPackageName(const std::string &name);
};

} // namespace erpcgen

#endif // _EMBEDDED_RPC__GOGENERATOR_H_
