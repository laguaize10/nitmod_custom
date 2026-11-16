// Test autonome : g++ -std=c++11 -I.. test_sig_rules.cpp -o test_sig_rules && ./test_sig_rules
#include "ccxac_sig_rules.h"
#include <cstdio>
using namespace ccxac::sigrules;

static int fails = 0;
static void expect(const char* label, Verdict got, Verdict want) {
    const bool ok = got == want;
    if (!ok) ++fails;
    std::printf("%s %-62s -> %d (attendu %d)\n", ok ? "OK  " : "FAIL", label, got, want);
}

static const char* KNOWN = "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa";
static const char* AVAST = "18a96dcde4ff053627ce25814dbe44ffd0d252f3";

int main() {
    expect("aswhook.dll vs dll,hook.dll,*",            evaluate("dll", "hook.dll", "*", "aswhook.dll", AVAST), NO_MATCH);
    expect("hook.dll vs dll,hook.dll,* (nom seul)",    evaluate("dll", "hook.dll", "*", "hook.dll", AVAST), LOG_ONLY);
    expect("hook.dll vs dll,hook.dll,<sha connu> ok",  evaluate("dll", "hook.dll", KNOWN, "hook.dll", KNOWN), CONFIRMED);
    expect("hook.dll vs dll,hook.dll,<sha> autre sha", evaluate("dll", "hook.dll", KNOWN, "hook.dll", AVAST), NO_MATCH);
    expect("legitimate_hook.dll vs dll,hook.dll,*",    evaluate("dll", "hook.dll", "*", "legitimate_hook.dll", AVAST), NO_MATCH);
    expect("legitimate_hook.dll vs hook.dll + sha",    evaluate("dll", "hook.dll", KNOWN, "legitimate_hook.dll", KNOWN), NO_MATCH);
    expect("inject.dll nom exact + sha connu",         evaluate("dll", "inject.dll", KNOWN, "inject.dll", KNOWN), CONFIRMED);
    expect("INJECT.DLL casse differente + sha",        evaluate("dll", "inject.dll", KNOWN, "INJECT.DLL", KNOWN), CONFIRMED);
    expect("DLL inconnue, aucune regle",               evaluate("dll", "hook.dll", "*", "nvd3dum.dll", AVAST), NO_MATCH);
    expect("joker explicite *hook.dll + sha connu",    evaluate("dll", "*hook.dll", KNOWN, "aswhook.dll", KNOWN), CONFIRMED);
    expect("joker explicite *hook.dll sans sha",       evaluate("dll", "*hook.dll", "*", "aswhook.dll", AVAST), LOG_ONLY);
    expect("nom * + sha connu (regle par empreinte)",  evaluate("dll", "*", KNOWN, "x.dll", KNOWN), CONFIRMED);
    expect("nom * + sha * (invalide)",                 evaluate("dll", "*", "*", "x.dll", AVAST), NO_MATCH);
    expect("sha mal forme (invalide)",                 evaluate("dll", "hook.dll", "zz", "hook.dll", AVAST), NO_MATCH);
    expect("type dll n'attrape pas un .exe",           evaluate("dll", "cheat.exe", KNOWN, "cheat.exe", KNOWN), NO_MATCH);
    expect("exe nom exact + sha",                      evaluate("exe", "cheat.exe", KNOWN, "cheat.exe", KNOWN), CONFIRMED);
    expect("exe: mycheat.exe vs cheat.exe + sha",      evaluate("exe", "cheat.exe", KNOWN, "mycheat.exe", KNOWN), NO_MATCH);
    expect("exe nom seul",                             evaluate("exe", "cheat.exe", "*", "cheat.exe", AVAST), LOG_ONLY);
    expect("process nom exact + sha",                  evaluate("process", "cheat.exe", KNOWN, "cheat.exe", KNOWN), CONFIRMED);
    expect("process nom partiel -> rien",              evaluate("process", "cheat", KNOWN, "cheat.exe", KNOWN), NO_MATCH);
    expect("Linux libx.so.1 type dll + sha",           evaluate("dll", "libx.so.1", KNOWN, "libx.so.1", KNOWN), CONFIRMED);
    std::printf(fails ? "\n%d ECHEC(S)\n" : "\nTous les tests passent\n", fails);
    return fails ? 1 : 0;
}
