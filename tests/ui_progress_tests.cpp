#include "UiProgress.hpp"
#include <iostream>
#include <sstream>

int main() {
    std::istringstream oldPrefs("2 0 1 1.2 0.6 1 0 1 1 0 5 0.45");
    auto old=fieldlite::ReadGraphicsPreferences(oldPrefs);
    if(!old.uiMotion||old.uiScale!=1||old.hudOpacity!=.6f||old.cameraShake) return 1;
    std::istringstream newPrefs("2 0 1 1.2 0.6 1 0 1 1 0 5 0.45 0 1.09");
    auto modern=fieldlite::ReadGraphicsPreferences(newPrefs);
    if(modern.uiMotion||modern.uiScale!=1.09f||modern.mouse!=5||modern.minimap) return 2;
    std::istringstream invalidUi("2 0 1 1.2 0.6 1 0 1 1 0 5 0.45 1 800");
    if(fieldlite::ReadGraphicsPreferences(invalidUi).uiScale!=1.15f) return 3;
    std::istringstream validCareer("10 6 153 89"), malformed("10 11 4 3"), missing("10 6");
    const auto c=flui::ReadCareer(validCareer);
    if(c.rounds!=10||c.wins!=6||c.kills!=153||c.deaths!=89) return 4;
    if(flui::ReadCareer(malformed).rounds!=0||flui::ReadCareer(missing).rounds!=0) return 5;
    std::istringstream kitData("7 2 1 1 1 3\n36 3 0 0 1 2\n-1 0 1 1 1 0\n8 90 1 1 1 0");
    const auto kits=flui::ReadKits(kitData);
    if(kits[7].optic!=fieldlite::Optic::Holographic||!kits[7].quiet||!kits[7].grip||
       !kits[7].largeMag||kits[7].paint!=3||kits[36].optic!=fieldlite::Optic::Scope) return 6;
    if(kits[8].quiet||kits[0].largeMag) return 7;
    std::cout<<"Meridian preference migration and career validation passed\n";
}
