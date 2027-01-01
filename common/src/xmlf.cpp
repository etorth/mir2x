#include <utility>
#include <cstring>
#include <algorithm>
#include <utf8.h>
#include "totype.hpp"
#include "strf.hpp"
#include "xmlf.hpp"
#include "fflerror.hpp"

bool xmlf::validXML(const char *xml)
{
    fflassert(str_haschar(xml));
    fflassert(utf8::is_valid(xml, xml + std::strlen(xml)));

    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    return xmlDoc.Parse(xml) == tinyxml2::XML_SUCCESS;
}

bool xmlf::validPar(const char *par)
{
    fflassert(str_haschar(par));
    fflassert(utf8::is_valid(par, par + std::strlen(par)));

    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    if(xmlDoc.Parse(par) != tinyxml2::XML_SUCCESS){
        return false;
    }

    auto root = xmlDoc.RootElement();
    if(!root){
        return false;
    }

    for(const char *cstr: {"par", "Par", "PAR"}){
        if(to_sv(root->Value()) == cstr){
            return true;
        }
    }

    return false;
}

bool xmlf::checkNodeName(const tinyxml2::XMLNode *node, const char *value, bool exact)
{
    fflassert(node);
    fflassert(node->ToElement());
    fflassert(str_haschar(value));

    if(exact){
        return std::strcmp(node->Value(), value) == 0;
    }
    else{
        return str_toupper(node->Value()) == str_toupper(value);
    }
}

bool xmlf::checkTextLeaf(const tinyxml2::XMLNode *node)
{
    fflassert(node);

    if(!node->NoChildren()){
        return false;
    }

    return node->ToText() != nullptr;
}

bool xmlf::checkEmojiLeaf(const tinyxml2::XMLNode *node)
{
    fflassert(node);

    if(!node->NoChildren()){
        return false;
    }

    if(!node->ToElement()){
        return false;
    }

    constexpr const char * emojiTags []
    {
        "EMOJI",
        "Emoji",
        "emoji",
    };

    for(size_t i = 0; i < std::extent<decltype(emojiTags)>::value; ++i){
        if(std::strcmp(emojiTags[i], node->ToElement()->Name()) == 0){
            return true;
        }
    }
    return false;
}

bool xmlf::checkImageLeaf(const tinyxml2::XMLNode *node)
{
    fflassert(node);

    if(!node->NoChildren()){
        return false;
    }

    if(!node->ToElement()){
        return false;
    }

    constexpr const char * imageTags []
    {
        "IMAGE",
        "Image",
        "image",
    };

    for(size_t i = 0; i < std::extent<decltype(imageTags)>::value; ++i){
        if(std::strcmp(imageTags[i], node->ToElement()->Name()) == 0){
            return true;
        }
    }
    return false;
}

bool xmlf::checkValidLeaf(const tinyxml2::XMLNode *node)
{
    fflassert(node);
    fflassert(node->NoChildren());

    return checkTextLeaf(node) || checkEmojiLeaf(node) || checkImageLeaf(node);
}

const char *xmlf::findAttribute(const tinyxml2::XMLNode *node, const char *attributeName, bool recursive)
{
    fflassert(node);

    for(; node; node = node->Parent()){
        if(auto element = node->ToElement()){
            if(auto attributeValue = element->Attribute(attributeName)){
                return attributeValue;
            }

            if(!recursive){
                return nullptr;
            }
        }
    }
    return nullptr;
}

bool xmlf::hasChild(tinyxml2::XMLNode *root, tinyxml2::XMLNode *child)
{
    fflassert(root);
    fflassert(child);

    while(child){
        if(child == root){
            return true;
        }
        child = child->Parent();
    }
    return false;
}

tinyxml2::XMLNode *xmlf::getNodeFirstLeaf(tinyxml2::XMLNode *node)
{
    fflassert(node);

    while(!node->NoChildren()){
        node = node->FirstChild();
    }
    return node;
}

tinyxml2::XMLNode *xmlf::getNodeLastLeaf(tinyxml2::XMLNode *node)
{
    fflassert(node);

    while(!node->NoChildren()){
        node = node->LastChild();
    }
    return node;
}

tinyxml2::XMLNode *xmlf::getPreviousLeaf(tinyxml2::XMLNode *node, tinyxml2::XMLNode *root)
{
    fflassert(node);
    fflassert(node->NoChildren());

    if(root){
        fflassert(xmlf::hasChild(root, node));
    }

    while(node && (node != root)){
        if(auto next = node->PreviousSibling()){
            return xmlf::getNodeLastLeaf(next);
        }
        node = node->Parent();
    }
    return nullptr;
}

tinyxml2::XMLNode *xmlf::getNextLeaf(tinyxml2::XMLNode *node, tinyxml2::XMLNode *root)
{
    fflassert(node);
    fflassert(node->NoChildren());

    if(root){
        fflassert(xmlf::hasChild(root, node));
    }

    while(node && (node != root)){
        if(auto next = node->NextSibling()){
            return xmlf::getNodeFirstLeaf(next);
        }
        node = node->Parent();
    }
    return nullptr;
}

bool xmlf::validTagName(const std::string &tagName)
{
    if(tagName.empty()){
        return false;
    }

    if(tagName.find(" \t") != std::string::npos){
        return false;
    }

    return std::find_if_not(tagName.begin(), tagName.end(), [](char ch) -> bool
    {
        return (ch >='0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    }) == tagName.end();
}

bool xmlf::validAttributeName(const std::string &attributeName)
{
    if(attributeName.empty()){
        return false;
    }

    if(attributeName.find(" \t") != std::string::npos){
        return false;
    }

    return std::find_if_not(attributeName.begin(), attributeName.end(), [](char ch) -> bool
    {
        return (ch >='0' && ch <= '9') || (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z');
    }) == attributeName.end();
}

std::string xmlf::buildXMLString(const std::string &tagName, const std::string &content, const std::vector<std::pair<std::string, std::string>> &attributeList)
{
    if(!xmlf::validTagName(tagName)){
        throw fflpanic("invalid tag name: {}", tagName);
    }

    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    auto elem = xmlDoc.NewElement(tagName.c_str());
    xmlDoc.InsertEndChild(elem);

    for(const auto &[name, value]: attributeList){
        if(!xmlf::validAttributeName(name)){
            throw fflpanic("invalid attribute name: {}", name);
        }
        elem->SetAttribute(name.c_str(), value.c_str());
    }
    elem->SetText(content.c_str());

    // compact: the result can be put inside a <par>
    // otherwise the printer appends a newline, which becomes part of the paragraph text
    tinyxml2::XMLPrinter printer(nullptr, true);
    xmlDoc.Print(&printer);
    return printer.CStr();
}

std::string xmlf::toParString(const char *format, ...)
{
    fflassert(format);
    std::string text;
    str_format(format, text);

    tinyxml2::XMLPrinter printer(nullptr, true);
    tinyxml2::XMLDocument xmlDoc(true, tinyxml2::PEDANTIC_WHITESPACE);
    const char *xmlString = "<par></par>";

    if(xmlDoc.Parse(xmlString) != tinyxml2::XML_SUCCESS){
        throw fflpanic("failed to parse xml template: {}", xmlString);
    }

    xmlDoc.RootElement()->SetText(text.c_str());
    xmlDoc.Print(&printer);
    return printer.CStr();
}

std::string xmlf::toString(const tinyxml2::XMLNode *node)
{
    fflassert(node);
    tinyxml2::XMLPrinter printer(nullptr, true);
    node->Accept(&printer);
    return printer.CStr();
}
