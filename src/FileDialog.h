#pragma once
#include <string>

// Janelas e arquivos do Windows usados na exportação de relatórios.
std::wstring PickSavePdfPath(const std::wstring& defaultName);   // vazio = cancelado
bool         WriteBinaryFile(const std::wstring& path, const std::string& data);
void         OpenWithShell(const std::wstring& path);            // abre no programa padrão
