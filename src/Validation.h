#pragma once
#include <ctime>
#include <string>
#include <vector>

// "31/12/2012" -> "2012-12-31"
bool ParseDateBR(const char* text, std::string& iso);

// "8:30", "08,30", "08.30" -> "08:30"
bool ParseTimeHM(const char* text, std::string& normalized);

std::string TrimCopy(const char* text);
std::string TodayBR();   // "dd/mm/aaaa"
std::string NowHM();     // "HH:MM"

// "2012-12-31" -> "31/12/2012" (devolve a entrada se estiver malformada)
std::string IsoToBR(const std::string& iso);

// Minutos entre dois "HH:MM"; 0 se malformado ou fim < início.
int DurationMinutes(const std::string& inicio, const std::string& fim);

// 90 -> "1h30"
std::string FormatDuration(int minutes);

// Troca \r \n \t por espaço (exibição em uma linha).
std::string FlattenLines(const std::string& text);

// "08:30" -> 510; -1 se inválido.
int HMToMinutes(const std::string& hm);

// 510 -> "08:30" (limita a 00:00..23:59).
std::string MinutesToHM(int minutes);

// Compara sem diferenciar A-Z/a-z: <0, 0 ou >0.
int CompareNoCase(const std::string& a, const std::string& b);

// Busca de substring sem diferenciar A-Z/a-z; needle vazio => true.
bool ContainsNoCase(const std::string& haystack, const std::string& needle);

// Data/hora local atual: "AAAA-MM-DD HH:MM:SS"
std::string NowDateTimeLocal();

// "AAAA-MM-DD HH:MM:SS" (hora local) -> time_t
bool ParseDateTimeLocal(const std::string& text, std::time_t& out);

// 3725 -> "01:02:05"
std::string FormatElapsed(long long seconds);

// Termos de um filtro de texto separados por vírgula. "a, b, !c" = contém "a" E contém "b"
// E não contém "c". Termos vazios são ignorados.
struct TextTerms {
    std::vector<std::string> include;
    std::vector<std::string> exclude;
};
TextTerms ParseTextTerms(const std::string& text);
