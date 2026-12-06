/*
 * Licensed to the Apache Software Foundation (ASF) under one or more
 * contributor license agreements.  See the NOTICE file distributed with
 * this work for additional information regarding copyright ownership.
 * The ASF licenses this file to You under the Apache License, Version 2.0
 * (the "License"); you may not use this file except in compliance with
 * the License.  You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

// Destroying a parser and a grammar pool holding a schema grammar must not
// allocate: destructors run when memory is exhausted too. The schema is
// loaded through a memory manager that then fails every allocation; the
// destructors must complete without asking it for memory.

#include <xercesc/framework/MemBufInputSource.hpp>
#include <xercesc/framework/MemoryManager.hpp>
#include <xercesc/framework/XMLGrammarPoolImpl.hpp>
#include <xercesc/internal/MemoryManagerImpl.hpp>
#include <xercesc/sax2/SAX2XMLReader.hpp>
#include <xercesc/sax2/XMLReaderFactory.hpp>
#include <xercesc/util/OutOfMemoryException.hpp>
#include <xercesc/util/PlatformUtils.hpp>
#include <xercesc/util/XMLUni.hpp>
#include <xercesc/validators/common/Grammar.hpp>

#include <iostream>

using namespace XERCES_CPP_NAMESPACE;

namespace
{

class FailingMemoryManager : public MemoryManager
{
public:
    bool fFailing = false;
    unsigned long fRefused = 0;

    MemoryManager* getExceptionMemoryManager() override
    {
        return XMLPlatformUtils::fgMemoryManager;
    }

    void* allocate(XMLSize_t size) override
    {
        if (fFailing)
        {
            ++fRefused;
            throw OutOfMemoryException();
        }
        return fImpl.allocate(size);
    }

    void deallocate(void* p) override
    {
        fImpl.deallocate(p);
    }

private:
    MemoryManagerImpl fImpl;
};

// Nested model groups give the content model a tree of ContentSpecNodes.
const char schema[] =
    "<xs:schema xmlns:xs='http://www.w3.org/2001/XMLSchema'"
    "           targetNamespace='urn:destructor-mem-test'"
    "           xmlns='urn:destructor-mem-test' elementFormDefault='qualified'>"
    "  <xs:element name='root'>"
    "    <xs:complexType>"
    "      <xs:sequence>"
    "        <xs:choice minOccurs='0' maxOccurs='unbounded'>"
    "          <xs:element name='a' type='xs:string'/>"
    "          <xs:sequence>"
    "            <xs:element name='b' type='xs:string'/>"
    "            <xs:choice>"
    "              <xs:element name='c' type='xs:int'/>"
    "              <xs:element name='d' type='xs:date'/>"
    "              <xs:sequence>"
    "                <xs:element name='e' type='xs:string' minOccurs='0'/>"
    "                <xs:element name='f' type='xs:string' maxOccurs='3'/>"
    "              </xs:sequence>"
    "            </xs:choice>"
    "          </xs:sequence>"
    "        </xs:choice>"
    "        <xs:element name='g' type='xs:string'/>"
    "      </xs:sequence>"
    "    </xs:complexType>"
    "  </xs:element>"
    "</xs:schema>";

} // namespace

int main()
{
    XMLPlatformUtils::Initialize();
    int result = 0;
    {
        FailingMemoryManager manager;
        XMLGrammarPoolImpl* pool = new (&manager) XMLGrammarPoolImpl(&manager);
        SAX2XMLReader* parser = XMLReaderFactory::createXMLReader(&manager, pool);
        parser->setFeature(XMLUni::fgSAX2CoreNameSpaces, true);
        parser->setFeature(XMLUni::fgXercesSchema, true);
        parser->setFeature(XMLUni::fgXercesSchemaFullChecking, true);

        MemBufInputSource source(reinterpret_cast<const XMLByte*>(schema),
                                 sizeof(schema) - 1, "schema.xsd", false, &manager);
        if (!parser->loadGrammar(source, Grammar::SchemaGrammarType, true))
        {
            std::cout << "The schema was not loaded." << std::endl;
            result = 1;
        }

        manager.fFailing = true;
        try
        {
            delete parser;
            delete pool;
        }
        catch (const OutOfMemoryException&)
        {
            std::cout << "A destructor threw OutOfMemoryException." << std::endl;
            result = 1;
        }
        std::cout << "Allocations during destruction: " << manager.fRefused << std::endl;
        if (manager.fRefused != 0)
            result = 1;
    }
    XMLPlatformUtils::Terminate();
    return result;
}
