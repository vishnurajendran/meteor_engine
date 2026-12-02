//
// Created by ssj5v on 03-10-2024.
//

#include "shaderasset.h"
#include "core/engine/assetmanagement/source/asset_sources.h"
#include "core/utils/logger.h"
#include "core/utils/serialisation_utils.h"
#include "pugixml.hpp"
#include "shader.h"
#include "shader_utils.h"
#include "core/memory/mnew.h"

const SString MShaderAsset::SHDR_ROOTNODE = "shader";
const SString MShaderAsset::SHDR_ATTRIB_BASE_SOURCE = "base";
const SString MShaderAsset::SHDR_PROPERTY_PARENT_NODE = "properties";
const SString MShaderAsset::SHDR_PROPERTY_CHILD_NODE = "property";
const SString MShaderAsset::SHDR_PROPERTY_CHILD_ATTRIB_KEY = "key";
const SString MShaderAsset::SHDR_PROPERTY_CHILD_ATTRIB_TYPE = "type";
const SString MShaderAsset::SHDR_PROPERTY_CHILD_ATTRIB_VALUE = "default";
const SString MShaderAsset::SHDR_VERT_PROGRAM_BEGIN = "#VERTEX_PASS";
const SString MShaderAsset::SHDR_VERT_PROGRAM_END = "#END_VERTEX_PASS";
const SString MShaderAsset::SHDR_FRAG_PROGRAM_BEGIN = "#FRAGMENT_PASS";
const SString MShaderAsset::SHDR_FRAG_PROGRAM_END = "#END_FRAGMENT_PASS";
const SString MShaderAsset::SHDR_COMP_PROGRAM_BEGIN = "#COMPUTE_PASS";
const SString MShaderAsset::SHDR_COMP_PROGRAM_END = "#END_COMPUTE_PASS";
const SString MShaderAsset::SHDR_CDATA_BEGIN = "<![CDATA[";
const SString MShaderAsset::SHDR_CDATA_END = "]]>";

const SString MShaderAsset::SHDR_VERTNODE = "vert";
const SString MShaderAsset::SHDR_FRAGNODE= "frag";
const SString MShaderAsset::SHDR_COMPNODE= "comp";

const SString MShaderAsset::SHDR_EXTENSIONS = "#extension GL_ARB_shading_language_include : require\n"
                                              "#extension GL_NV_uniform_buffer_std430_layout : require\n";
const SString MShaderAsset::SHDR_DEFINE_COMPILE_VERT =  "#define COMPILE_VERTEX\n";
const SString MShaderAsset::SHDR_DEFINE_COMPILE_FRAG =  "#define COMPILE_FRAGMENT\n";
const SString MShaderAsset::SHDR_DEFINE_COMPILE_COMP =  "#define COMPILE_COMPUTE\n";

const SString MShaderAsset::SHDR_FALLBACK_MISSING_VERT_PASS = "#define NO_VERTEX_PASS_DEFINED\n";
const SString MShaderAsset::SHDR_FALLBACK_MISSING_FRAG_PASS = "#define NO_FRAGMENT_PASS_DEFINED\n";

void MShaderAsset::loadShader()
{
    const auto source = MAssetSources::getActive();

    SString data;
    if (!source->readText(path, data))
    {
        MERROR("MShaderAsset::loadShader(): Failed to read file " + path);
        valid = shader != nullptr;
        return;
    }

    bool hasVertPass = data.find(SHDR_VERT_PROGRAM_BEGIN) != std::string::npos &&
        data.find(SHDR_VERT_PROGRAM_END) != std::string::npos;

    bool hasFragPass = data.find(SHDR_FRAG_PROGRAM_BEGIN) != std::string::npos &&
        data.find(SHDR_FRAG_PROGRAM_END) != std::string::npos;

    bool hasCompPass = data.find(SHDR_COMP_PROGRAM_BEGIN) != std::string::npos &&
        data.find(SHDR_COMP_PROGRAM_END) != std::string::npos;

    // replace files correctly
    data.replace(SHDR_VERT_PROGRAM_BEGIN, STR("<" + SHDR_VERTNODE.str() + ">") + SHDR_CDATA_BEGIN);
    data.replace(SHDR_FRAG_PROGRAM_BEGIN, STR("<" + SHDR_FRAGNODE.str() + ">") + SHDR_CDATA_BEGIN);
    data.replace(SHDR_VERT_PROGRAM_END, SHDR_CDATA_END + STR("</" + SHDR_VERTNODE.str() + ">"));
    data.replace(SHDR_FRAG_PROGRAM_END, SHDR_CDATA_END + STR("</" + SHDR_FRAGNODE.str() + ">"));
    data.replace(SHDR_COMP_PROGRAM_BEGIN, STR("<" + SHDR_COMPNODE.str() + ">") + SHDR_CDATA_BEGIN);
    data.replace(SHDR_COMP_PROGRAM_END, SHDR_CDATA_END + STR("</" + SHDR_COMPNODE.str() + ">"));

    pugi::xml_document document;
    auto parseRes = document.load_string(data.c_str(), pugi::parse_default);
    if (parseRes.status != pugi::status_ok)
    {
        MERROR(STR("MShaderAsset::loadShader(): Failed to parse shader file - ") + parseRes.description() + "\n");
        valid = shader != nullptr;
        return;
    }

    pugi::xml_node rootNode = document.child(SHDR_ROOTNODE.c_str());
    if (!rootNode)
    {
        MERROR("MShaderAsset::loadShader(): shader file structure incorrect, missing shader-tree");
        valid = shader != nullptr;
        return;
    }

    auto loadedBasePath = STR(rootNode.attribute(SHDR_ATTRIB_BASE_SOURCE.c_str()).value());

    MShaderBase* built = nullptr;
    if (hasCompPass)
    {
        if (hasVertPass || hasFragPass || !loadedBasePath.empty())
            MWARN("MShaderAsset::loadShader(): " + path + " has a compute pass - its vertex/fragment passes and base source are ignored");
        built = loadAsComputeShader(rootNode);
    }
    else if (loadedBasePath.empty())
    {
        //Shader is not using a base shader file, compile as if it is an independent shader
        built = loadAsIndependantShader(rootNode, hasVertPass, hasFragPass);
    }
    else
    {
        // The base file goes through the asset source too, so it must be
        // included when the project is packaged.
        auto baseSource = STR("");
        if (!source->readText(loadedBasePath, baseSource))
        {
            MERROR("MShaderAsset::loadShader(): Failed to read base source " + loadedBasePath
                   + " (referenced by " + path + ")");
            valid = shader != nullptr;
            return;
        }
        built = loadAsSubShader(rootNode, baseSource, hasVertPass, hasFragPass);
    }

    if (!built)
    {
        valid = shader != nullptr;
        return;
    }

    if (shader)
        retiredShaders.push_back(shader);
    shader         = built;
    baseSourcePath = loadedBasePath;
    valid          = true;
}

MStandardShader* MShaderAsset::loadAsSubShader(const pugi::xml_node& rootNode, const SString& baseSource, const bool& hasVertPass,
                                   const bool& hasFragPass)
{
    auto nameAndVersiontring = getShaderNameAndVersion(rootNode);
    name = nameAndVersiontring.first;
    auto versionStr = nameAndVersiontring.second + "\n";
    auto extension = SHDR_EXTENSIONS;

    SString vertexSource = versionStr + extension + SHDR_DEFINE_COMPILE_VERT + (!hasVertPass? SHDR_FALLBACK_MISSING_VERT_PASS : "") +
        baseSource;

    SString fragmentSource = versionStr + extension + SHDR_DEFINE_COMPILE_FRAG +(!hasFragPass? SHDR_FALLBACK_MISSING_FRAG_PASS : "") +
        baseSource;

    if (hasVertPass)
    {
        vertexSource += rootNode.child(SHDR_VERTNODE.c_str()).text().get();
    }

    if (hasFragPass)
    {
        fragmentSource += rootNode.child(SHDR_FRAGNODE.c_str()).text().get();
    }

    std::vector<SString> propOrder;
    const auto properties = getShaderProperties(rootNode, propOrder);
    auto* built = mnew<MStandardShader>(vertexSource, fragmentSource, properties);
    built->setName(name);
    built->setPropertyOrder(propOrder);
    return built;
}

MStandardShader* MShaderAsset::loadAsIndependantShader(const pugi::xml_node& rootNode, const bool& hasVertPass,const bool& hasFragPass)
{
    auto nameAndVersiontring = getShaderNameAndVersion(rootNode);
    name = nameAndVersiontring.first;
    auto versionStr = nameAndVersiontring.second + "\n";
    auto extension = SHDR_EXTENSIONS;

    SString vertexSource = versionStr + extension + SHDR_DEFINE_COMPILE_VERT;
    SString fragmentSource = versionStr + extension + SHDR_DEFINE_COMPILE_FRAG;

    if (!hasVertPass)
    {
        MERROR("MShaderAsset::loadAsIndependantShader(): shader file structure incorrect, Vertex Program Missing");
        return nullptr;
    }

    if (!hasFragPass)
    {
        MERROR("MShaderAsset::loadAsIndependantShader(): shader file structure incorrect, Fragment Program Missing");
        return nullptr;
    }

    vertexSource += rootNode.child(SHDR_VERTNODE.c_str()).text().get();
    fragmentSource += rootNode.child(SHDR_FRAGNODE.c_str()).text().get();

    std::vector<SString> propOrder;
    const auto properties = getShaderProperties(rootNode, propOrder);
    auto* built = mnew<MStandardShader>(vertexSource, fragmentSource, properties);
    built->setName(name);
    built->setPropertyOrder(propOrder);
    return built;
}


MComputeShader* MShaderAsset::loadAsComputeShader(const pugi::xml_node& rootNode)
{
    auto nameAndVersiontring = getShaderNameAndVersion(rootNode);
    name = nameAndVersiontring.first;
    auto versionStr = nameAndVersiontring.second + "\n";

    const SString computeSource = versionStr + SHDR_EXTENSIONS + SHDR_DEFINE_COMPILE_COMP
                                + rootNode.child(SHDR_COMPNODE.c_str()).text().get();

    std::vector<SString> propOrder;
    const auto properties = getShaderProperties(rootNode, propOrder);
    auto* built = mnew<MComputeShader>(computeSource, properties);
    built->setName(name);
    built->setPropertyOrder(propOrder);
    return built;
}

std::unordered_map<SString, SShaderPropertyValue> MShaderAsset::getShaderProperties(
    pugi::xml_node node, std::vector<SString>& outOrder)
{
    std::unordered_map<SString, SShaderPropertyValue> properties;
    outOrder.clear();

    if (!node.child(SHDR_PROPERTY_PARENT_NODE.c_str())) {
        MERROR("MShaderAsset::loadShader(): shader file structure incorrect - missing fragment program tree");
        return properties;
    }

    for (auto child: node.child(SHDR_PROPERTY_PARENT_NODE.c_str())) {
        if (STR(child.name()) != SHDR_PROPERTY_CHILD_NODE.c_str()) {
            MWARN("MShaderAsset:loadShader(): shader file structure incorrect - missing property name");
            continue;
        }

        if (!child.attribute(SHDR_PROPERTY_CHILD_ATTRIB_KEY.c_str())) {
            MWARN("MShaderAsset::loadShader(): property key missing");
            continue;
        }
        SString key = child.attribute(SHDR_PROPERTY_CHILD_ATTRIB_KEY.c_str()).value();
        if (properties.contains(key)) {
            MWARN("MShaderAsset::loadShader(): property value already exists");
            continue;
        }

        if (!child.attribute(SHDR_PROPERTY_CHILD_ATTRIB_TYPE.c_str())) {
            MWARN("MShaderAsset::loadShader(): property type missing");
            continue;
        }
        SShaderPropertyType type = MShaderUtility::parsePropertyType(child.attribute(SHDR_PROPERTY_CHILD_ATTRIB_TYPE.c_str()).value());
        SShaderPropertyValue value;
        if (!child.attribute(SHDR_PROPERTY_CHILD_ATTRIB_VALUE.c_str())) {
            MWARN("MShaderAsset::loadShader(): property type missing");
            continue;
        } else {
            MShaderUtility::parseValue(child.attribute(SHDR_PROPERTY_CHILD_ATTRIB_VALUE.c_str()).value(), value, type);
        }
        properties[key] = value;
        outOrder.push_back(key);
    }
    return properties;
}

std::pair<SString, SString> MShaderAsset::getShaderNameAndVersion(pugi::xml_node node) {

    if (!node.attribute("name")) {
        MERROR("MShaderAsset::loadShader(): shader file structure incorrect - missing shader attrib name");
        return std::make_pair("", "");
    }
    auto name = STR(node.attribute("name").value());
    if (!node.attribute("version")) {
        MERROR("MShaderAsset::loadShader(): shader file structure incorrect - missing shader attrib version");
        return std::make_pair("", "");
    }
    auto version = STR(node.attribute("version").value());
    auto versionStr = STR("#version ") + version + "\n";
    return std::make_pair(name, versionStr);
}

MShaderAsset::MShaderAsset(const SString &path) : MAsset(path) {
    name = STR("ShaderAsset");
    loadShader();
}

MShaderAsset::~MShaderAsset() {
    // Delete regardless of `valid`: the old code leaked the shader whenever
    // the last reload had failed.
    delete shader;
    for (auto* old : retiredShaders)
        delete old;
    retiredShaders.clear();
}

MStandardShader* MShaderAsset::getShader() const {
    return dynamic_cast<MStandardShader*>(shader);
}

MComputeShader* MShaderAsset::getComputeShader() const {
    return dynamic_cast<MComputeShader*>(shader);
}

bool MShaderAsset::isComputeShader() const {
    return shader && shader->isCompute();
}