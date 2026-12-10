# Finance

C6 Bank statements into Firefly III.

`barch finance import` consolidates C6 Bank statements into Firefly III
(the URL in `~/.config/firefly/config.json`). Drop the files in `~/.config/firefly/learning/` and run it:

- the checking account CSV export, the closed card invoices (PDF) and, for the invoice that is
  still open (the app does not export it), screenshots of it with the last two entries of each
  repeated at the top of the next. Claude reads the screenshots; the overlap is merged and each
  card has to add up to the subtotal on screen, or nothing goes in.
- every line is classified with `~/.config/firefly/dictionary.json`, learned from the Firefly
  history (descriptions, accounts, categories, IOF as a split, the additional card of Beatriz as one
  entry per invoice, investments left out). Unknown lines are asked in the terminal and learned;
  names whose description changes per purchase (Amazon, Mercado Livre…) are always asked, with
  the last one pre-filled.
- an optional `answers.json` in the inbox answers ahead of time the lines the dictionary does not
  settle (the month's purchases, read from the stores' order pages): a list of `{"account": "card" |
  "checking", "date": "DD/MM/YYYY", "amount", "description", "destination", "category"}`, each one
  used for one line of that date and amount (refunds by their positive amount, checking debits
  negative) and not learned. Installments get `(n/N)` appended as usual; whatever is left over is
  asked in the terminal.
- invoice payments from the checking account are transfers to the card: "Pagamento de Cartão" when
  made between the closing (day 8) and the due date (day 15), "Adiantamento de Fatura" on any other
  day (paid ahead, to free the limit).
- payments shown in the open invoice ("Pagto Debito em Conta") are left out: they come in from the
  checking account as transfers. Merchants the PDF splits from their acquirer (`MLP *KABUM`,
  `EC *PICHAU`) keep the merchant in the name, so the dictionary never learns "MLP" alone.
- lines already consolidated are skipped (a ledger of lines seen, plus the same amount on the same
  account a few days around in Firefly), so repeating a file is harmless. The plan is shown before
  anything is written; afterwards the files move to `~/.config/firefly/processed/<date>/`.
- `Rendimentos (C6 Bank)` and `Rendimentos (C6 Global Invest)` stay manual (internet banking).

Token, `config.json` (URL, PDF password), dictionary and files never enter the repo (the dictionary
holds people's names, addresses and what each payment was). With `"shared_dir"` in `config.json`,
the dictionary, the ledger and the import logs (IDs of everything written) live in that folder
instead of `~/.config/firefly` and `~/.local/state/barch/finance/`: here it is the NAS,
`/mnt/nasfrutuozo/organization/desktops/bcfrutuozo/finance`, so Linux and Windows (the same folder as
`//NASfrutuozo/organization/desktops/bcfrutuozo/finance`) learn from and skip the same lines. If that
folder is not reachable the import stops instead of using a stale local copy. On Windows it runs as
`python finance/import.py` with its own `~/.config/firefly` (token, `config.json`), Poppler's
`pdftotext` and `claude` on the PATH.
