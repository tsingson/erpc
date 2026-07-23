/*
 * Copyright 2026 NXP
 *
 * SPDX-License-Identifier: BSD-3-Clause
 */

#include "GoGenerator.hpp"

#include "Logging.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>

using namespace erpcgen;
using namespace cpptempl;
using namespace std;

// Templates strings converted from text files by txt_to_c.py.
extern const char *const kGoCommon;
extern const char *const kGoCoders;

GoGenerator::GoGenerator(InterfaceDefinition *def) : Generator(def, generator_type_t::kGo)
{
    if (m_def->hasProgramSymbol())
    {
        Symbol *program = m_def->getProgramSymbol();
        assert(program);
        setTemplateComments(program, m_templateData);
    }
}

void GoGenerator::generate()
{
    data_list empty;
    m_templateData["enums"] = empty;
    m_templateData["consts"] = empty;
    m_templateData["structs"] = empty;

    findGroupDataTypes();
    makeIncludesTemplateData();
    makeConstTemplateData();
    makeEnumsTemplateData();

    for (Group *group : m_groups)
    {
        data_map groupTemplate;
        groupTemplate["name"] = group->getName();
        groupTemplate["includes"] = makeGroupIncludesTemplateData(group);
        groupTemplate["symbolsMap"] = makeGroupSymbolsTemplateData(group);
        groupTemplate["interfaces"] = makeGroupInterfacesTemplateData(group);
        group->setTemplate(groupTemplate);

        generateGroupOutputFiles(group);
    }
}

void GoGenerator::generateOutputFiles(const std::string &fileNameExtension)
{
    string moduleDir = fileNameExtension + "_go";
    filesystem::path dir(moduleDir);
    dir = m_outputDirectory / dir;
    filesystem::create_directories(dir);

    m_templateData["goPackage"] = toPackageName(fileNameExtension);

    generateOutputFile(moduleDir + "/types.go", "go_common", m_templateData, kGoCommon);
    generateOutputFile(moduleDir + "/codec.go", "go_coders", m_templateData, kGoCoders);
}

data_map GoGenerator::makeGroupSymbolsTemplateData(Group *group)
{
    data_map symbolsTemplate;
    set<string> names;
    data_list structs;

    for (Symbol *symbol : (group->getInterfaces().empty() ? m_globals->getSymbolVector() : group->getSymbols()))
    {
        if (!symbol->isDatatypeSymbol())
        {
            continue;
        }

        DataType *dataType = dynamic_cast<DataType *>(symbol);
        assert(dataType);

        if (dataType->getDataType() == DataType::data_type_t::kStructType)
        {
            StructType *structType = dynamic_cast<StructType *>(symbol);
            if (structType == nullptr)
            {
                continue;
            }

            string name = toExportedName(getOutputName(structType));
            if (names.find(name) != names.end())
            {
                continue;
            }

            data_map info;
            info["name"] = name;
            setTemplateComments(structType, info);
            setStructMembersTemplateData(structType, info);

            names.insert(name);
            structs.push_back(info);
        }
    }

    symbolsTemplate["structs"] = structs;
    symbolsTemplate["unions"] = data_list();
    symbolsTemplate["aliases"] = data_list();

    return symbolsTemplate;
}

data_map GoGenerator::getFunctionTemplateData(Group *group, Function *fn)
{
    (void)group;
    (void)fn;
    return {};
}

data_map GoGenerator::getFunctionTypeTemplateData(Group *group, FunctionType *fn)
{
    (void)group;
    (void)fn;
    return {};
}

void GoGenerator::setTemplateComments(Symbol *symbol, data_map &symbolInfo)
{
    symbolInfo["mlComment"] = symbol->getMlComment();
    symbolInfo["ilComment"] = symbol->getIlComment();
}

string GoGenerator::getFunctionPrototype(Group *group, FunctionBase *fn, const string &interfaceName, const string &name,
                                         bool insideInterfaceCall)
{
    (void)group;
    (void)fn;
    (void)interfaceName;
    (void)name;
    (void)insideInterfaceCall;
    return "";
}

void GoGenerator::makeConstTemplateData()
{
    data_list consts;

    for (auto it : m_globals->getSymbolsOfType(Symbol::symbol_type_t::kConstSymbol))
    {
        ConstType *constType = dynamic_cast<ConstType *>(it);
        assert(constType);

        data_map info;
        info["name"] = toExportedName(getOutputName(constType));
        info["value"] = constType->getValue()->toString();
        info["type"] = getGoTypeName(constType->getDataType());
        setTemplateComments(constType, info);
        consts.push_back(info);
    }

    m_templateData["consts"] = consts;
}

void GoGenerator::makeEnumsTemplateData()
{
    data_list enums;

    for (auto it : getDataTypesFromSymbolScope(m_globals, DataType::data_type_t::kEnumType))
    {
        EnumType *enumType = dynamic_cast<EnumType *>(it);
        assert(enumType);

        data_map enumInfo;
        enumInfo["name"] = toExportedName(getOutputName(enumType));
        setTemplateComments(enumType, enumInfo);

        data_list members;
        for (auto member : enumType->getMembers())
        {
            data_map memberInfo;
            memberInfo["name"] = toExportedName(member->getName());
            memberInfo["value"] = member->getValue();
            setTemplateComments(member, memberInfo);
            members.push_back(memberInfo);
        }

        enumInfo["members"] = members;
        enums.push_back(enumInfo);
    }

    m_templateData["enums"] = enums;
}

void GoGenerator::setStructMembersTemplateData(StructType *structType, data_map &structInfo)
{
    data_list members;
    string encodeBody;
    string decodeBody;
    for (auto member : structType->getMembers())
    {
        data_map memberInfo;
        memberInfo["name"] = getOutputName(member);
        memberInfo["goName"] = toExportedName(getOutputName(member));
        memberInfo["goType"] = getGoTypeName(member->getDataType());

        string memberExpr = "v." + memberInfo["goName"]->getvalue();
        encodeBody += buildEncodeForType(member->getDataType(), memberExpr, 1);
        decodeBody += buildDecodeForType(member->getDataType(), memberExpr, 1);

        setTemplateComments(member, memberInfo);
        members.push_back(memberInfo);
    }
    structInfo["members"] = members;
    structInfo["encodeBody"] = encodeBody;
    structInfo["decodeBody"] = decodeBody;
}

string GoGenerator::buildEncodeForType(DataType *t, const string &expr, int depth)
{
    t = t->getTrueDataType();
    string pad = indent(depth);

    switch (t->getDataType())
    {
        case DataType::data_type_t::kArrayType:
        {
            ArrayType *arrayType = dynamic_cast<ArrayType *>(t);
            assert(arrayType);

            string idx = "i" + to_string(depth);
            string out = pad + "for " + idx + " := range " + expr + " {\n";
            out += buildEncodeForType(arrayType->getElementType(), expr + "[" + idx + "]", depth + 1);
            out += pad + "}\n";
            return out;
        }
        case DataType::data_type_t::kBuiltinType:
        {
            BuiltinType *builtin = dynamic_cast<BuiltinType *>(t);
            assert(builtin);
            string method;
            switch (builtin->getBuiltinType())
            {
                case BuiltinType::builtin_type_t::kBoolType:
                    method = "WriteBool";
                    break;
                case BuiltinType::builtin_type_t::kInt8Type:
                    method = "WriteInt8";
                    break;
                case BuiltinType::builtin_type_t::kInt16Type:
                    method = "WriteInt16";
                    break;
                case BuiltinType::builtin_type_t::kInt32Type:
                    method = "WriteInt32";
                    break;
                case BuiltinType::builtin_type_t::kInt64Type:
                    method = "WriteInt64";
                    break;
                case BuiltinType::builtin_type_t::kUInt8Type:
                    method = "WriteUint8";
                    break;
                case BuiltinType::builtin_type_t::kUInt16Type:
                    method = "WriteUint16";
                    break;
                case BuiltinType::builtin_type_t::kUInt32Type:
                    method = "WriteUint32";
                    break;
                case BuiltinType::builtin_type_t::kUInt64Type:
                    method = "WriteUint64";
                    break;
                case BuiltinType::builtin_type_t::kFloatType:
                    method = "WriteFloat32";
                    break;
                case BuiltinType::builtin_type_t::kDoubleType:
                    method = "WriteFloat64";
                    break;
                case BuiltinType::builtin_type_t::kStringType:
                    method = "WriteString";
                    break;
                case BuiltinType::builtin_type_t::kBinaryType:
                    method = "WriteBinary";
                    break;
                default:
                    method = "";
                    break;
            }

            if (!method.empty())
            {
                return pad + "if err := codec." + method + "(" + expr + "); err != nil { return err }\n";
            }
            return pad + "return errors.New(\"unsupported builtin type\")\n";
        }
        case DataType::data_type_t::kEnumType:
        {
            return pad + "if err := codec.WriteInt32(int32(" + expr + ")); err != nil { return err }\n";
        }
        case DataType::data_type_t::kListType:
        {
            ListType *listType = dynamic_cast<ListType *>(t);
            assert(listType);

            string idx = "i" + to_string(depth);
            string out = pad + "if err := codec.WriteUint32(uint32(len(" + expr + "))); err != nil { return err }\n";
            out += pad + "for " + idx + " := range " + expr + " {\n";
            out += buildEncodeForType(listType->getElementType(), expr + "[" + idx + "]", depth + 1);
            out += pad + "}\n";
            return out;
        }
        case DataType::data_type_t::kStructType:
        {
            return pad + "if err := " + expr + ".Encode(codec); err != nil { return err }\n";
        }
        default:
        {
            return pad + "return errors.New(\"unsupported type in generated encoder\")\n";
        }
    }
}

string GoGenerator::buildDecodeForType(DataType *t, const string &expr, int depth)
{
    t = t->getTrueDataType();
    string pad = indent(depth);

    switch (t->getDataType())
    {
        case DataType::data_type_t::kArrayType:
        {
            ArrayType *arrayType = dynamic_cast<ArrayType *>(t);
            assert(arrayType);

            string idx = "i" + to_string(depth);
            string out = pad + "for " + idx + " := range " + expr + " {\n";
            out += buildDecodeForType(arrayType->getElementType(), expr + "[" + idx + "]", depth + 1);
            out += pad + "}\n";
            return out;
        }
        case DataType::data_type_t::kBuiltinType:
        {
            BuiltinType *builtin = dynamic_cast<BuiltinType *>(t);
            assert(builtin);
            string method;
            switch (builtin->getBuiltinType())
            {
                case BuiltinType::builtin_type_t::kBoolType:
                    method = "ReadBool";
                    break;
                case BuiltinType::builtin_type_t::kInt8Type:
                    method = "ReadInt8";
                    break;
                case BuiltinType::builtin_type_t::kInt16Type:
                    method = "ReadInt16";
                    break;
                case BuiltinType::builtin_type_t::kInt32Type:
                    method = "ReadInt32";
                    break;
                case BuiltinType::builtin_type_t::kInt64Type:
                    method = "ReadInt64";
                    break;
                case BuiltinType::builtin_type_t::kUInt8Type:
                    method = "ReadUint8";
                    break;
                case BuiltinType::builtin_type_t::kUInt16Type:
                    method = "ReadUint16";
                    break;
                case BuiltinType::builtin_type_t::kUInt32Type:
                    method = "ReadUint32";
                    break;
                case BuiltinType::builtin_type_t::kUInt64Type:
                    method = "ReadUint64";
                    break;
                case BuiltinType::builtin_type_t::kFloatType:
                    method = "ReadFloat32";
                    break;
                case BuiltinType::builtin_type_t::kDoubleType:
                    method = "ReadFloat64";
                    break;
                case BuiltinType::builtin_type_t::kStringType:
                    method = "ReadString";
                    break;
                case BuiltinType::builtin_type_t::kBinaryType:
                    method = "ReadBinary";
                    break;
                default:
                    method = "";
                    break;
            }

            if (!method.empty())
            {
                return pad + "if v, err := codec." + method + "(); err != nil { return err } else { " + expr +
                       " = v }\n";
            }
            return pad + "return errors.New(\"unsupported builtin type\")\n";
        }
        case DataType::data_type_t::kEnumType:
        {
            string enumName = getGoTypeName(t);
            return pad + "if v, err := codec.ReadInt32(); err != nil { return err } else { " + expr + " = " +
                   enumName + "(v) }\n";
        }
        case DataType::data_type_t::kListType:
        {
            ListType *listType = dynamic_cast<ListType *>(t);
            assert(listType);

            string n = "n" + to_string(depth);
            string idx = "i" + to_string(depth);
            string elemType = getGoTypeName(listType->getElementType());

            string out = pad + "";
            out += "if " + n + ", err := codec.ReadUint32(); err != nil { return err } else {\n";
            out += pad + "    " + expr + " = make([]" + elemType + ", " + n + ")\n";
            out += pad + "    for " + idx + " := uint32(0); " + idx + " < " + n + "; " + idx + "++ {\n";
            out += buildDecodeForType(listType->getElementType(), expr + "[" + idx + "]", depth + 2);
            out += pad + "    }\n";
            out += pad + "}\n";
            return out;
        }
        case DataType::data_type_t::kStructType:
        {
            return pad + "if err := " + expr + ".Decode(codec); err != nil { return err }\n";
        }
        default:
        {
            return pad + "return errors.New(\"unsupported type in generated decoder\")\n";
        }
    }
}

string GoGenerator::indent(int depth)
{
    return string(static_cast<size_t>(depth) * 4U, ' ');
}

string GoGenerator::getGoTypeName(DataType *t)
{
    switch (t->getDataType())
    {
        case DataType::data_type_t::kAliasType:
        {
            return getGoTypeName(t->getTrueDataType());
        }
        case DataType::data_type_t::kArrayType:
        {
            ArrayType *arrayType = dynamic_cast<ArrayType *>(t);
            assert(arrayType);
            return "[" + to_string(arrayType->getElementCount()) + "]" + getGoTypeName(arrayType->getElementType());
        }
        case DataType::data_type_t::kBuiltinType:
        {
            BuiltinType *builtin = dynamic_cast<BuiltinType *>(t);
            assert(builtin);
            switch (builtin->getBuiltinType())
            {
                case BuiltinType::builtin_type_t::kBoolType:
                    return "bool";
                case BuiltinType::builtin_type_t::kInt8Type:
                    return "int8";
                case BuiltinType::builtin_type_t::kInt16Type:
                    return "int16";
                case BuiltinType::builtin_type_t::kInt32Type:
                    return "int32";
                case BuiltinType::builtin_type_t::kInt64Type:
                    return "int64";
                case BuiltinType::builtin_type_t::kUInt8Type:
                    return "uint8";
                case BuiltinType::builtin_type_t::kUInt16Type:
                    return "uint16";
                case BuiltinType::builtin_type_t::kUInt32Type:
                    return "uint32";
                case BuiltinType::builtin_type_t::kUInt64Type:
                    return "uint64";
                case BuiltinType::builtin_type_t::kFloatType:
                    return "float32";
                case BuiltinType::builtin_type_t::kDoubleType:
                    return "float64";
                case BuiltinType::builtin_type_t::kStringType:
                    return "string";
                case BuiltinType::builtin_type_t::kBinaryType:
                    return "[]byte";
                default:
                    return "interface{}";
            }
        }
        case DataType::data_type_t::kEnumType:
        case DataType::data_type_t::kStructType:
        {
            return toExportedName(getOutputName(t));
        }
        case DataType::data_type_t::kListType:
        {
            ListType *listType = dynamic_cast<ListType *>(t);
            assert(listType);
            return "[]" + getGoTypeName(listType->getElementType());
        }
        case DataType::data_type_t::kUnionType:
        {
            return "interface{}";
        }
        case DataType::data_type_t::kFunctionType:
        {
            return "interface{}";
        }
        case DataType::data_type_t::kVoidType:
        {
            return "struct{}";
        }
        default:
        {
            return "interface{}";
        }
    }
}

string GoGenerator::toExportedName(const string &name)
{
    if (name.empty())
    {
        return "Anonymous";
    }

    string out = name;
    for (size_t i = 0; i < out.size(); ++i)
    {
        if (!isalnum(static_cast<unsigned char>(out[i])))
        {
            out[i] = '_';
        }
    }

    out[0] = static_cast<char>(toupper(static_cast<unsigned char>(out[0])));
    return out;
}

string GoGenerator::toPackageName(const string &name)
{
    string out;
    out.reserve(name.size());
    for (char c : name)
    {
        if (isalnum(static_cast<unsigned char>(c)) || c == '_')
        {
            out.push_back(static_cast<char>(tolower(static_cast<unsigned char>(c))));
        }
        else
        {
            out.push_back('_');
        }
    }

    if (out.empty())
    {
        out = "erpcgen";
    }

    if (isdigit(static_cast<unsigned char>(out[0])) != 0)
    {
        out = string("erpc_") + out;
    }

    return out;
}
