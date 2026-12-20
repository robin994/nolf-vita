#pragma once
#include <cstddef>
namespace mission::local {
void connect();
void disconnect();
bool send(bool fromServer,void* data,size_t size);
bool receive(bool onServer,void* data,size_t size);
}
