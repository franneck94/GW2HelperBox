#pragma once

#include <string>

/* The cards of the Calculators tab that compare what can be sold on the trading post. */
namespace Conversions
{
    /* What the currencies of the wallet are worth in gold. */
    void render_currency_converter(float width);
    /* Whether an item brings more when it is sold or when it is salvaged. */
    void render_salvage_calculator(float width);

    struct WalletValue
    {
        bool is_loading = false;
        std::string error;
        long long gold = 0;       // in copper
        long long currencies = 0; // what the other currencies bring after tax
    };
    /* Loads the wallet and the prices on the first call. */
    WalletValue wallet_value();
    void refresh_wallet();
}
