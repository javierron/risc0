#include "chibicc.h"

//
// Simple macro table for object-like macros
//

#define MAX_MACROS 256

typedef struct {
  char *name;
  Token *body;  // Token list for the macro body (NULL for empty)
} Macro;

static Macro macros[MAX_MACROS];
static int macro_count = 0;

static Macro *find_macro(Token *tok) {
  for (int i = 0; i < macro_count; i++) {
    if (strlen(macros[i].name) == tok->len &&
        memcmp(macros[i].name, tok->loc, tok->len) == 0)
      return &macros[i];
  }
  return NULL;
}

static void add_macro(char *name, Token *body) {
  if (macro_count >= MAX_MACROS)
    error("too many macros");
  macros[macro_count].name = name;
  macros[macro_count].body = body;
  macro_count++;
}

static bool is_hash(Token *tok) {
  return tok->at_bol && equal(tok, "#");
}

static Token *copy_token(Token *tok) {
  Token *t = xcalloc(1, sizeof(Token));
  *t = *tok;
  t->next = NULL;
  return t;
}

// Copy a token list
static Token *copy_token_list(Token *tok) {
  Token head = {};
  Token *cur = &head;
  for (; tok && tok->kind != TK_EOF; tok = tok->next)
    cur = cur->next = copy_token(tok);
  return head.next;
}

// Append tok2 to the end of tok1.
static Token *append(Token *tok1, Token *tok2) {
  if (!tok1 || tok1->kind == TK_EOF)
    return tok2;

  Token head = {};
  Token *cur = &head;

  for (; tok1 && tok1->kind != TK_EOF; tok1 = tok1->next)
    cur = cur->next = copy_token(tok1);
  cur->next = tok2;
  return head.next;
}

// Skip tokens until end of line
static Token *skip_line(Token *tok) {
  while (tok->kind != TK_EOF && !tok->at_bol)
    tok = tok->next;
  return tok;
}

// Read tokens until end of line (for macro body)
static Token *read_line(Token *tok, Token **rest) {
  Token head = {};
  Token *cur = &head;
  while (tok->kind != TK_EOF && !tok->at_bol) {
    cur = cur->next = copy_token(tok);
    tok = tok->next;
  }
  *rest = tok;
  return head.next;
}

// Visit all tokens in `tok` while evaluating preprocessing
// macros and directives.
static Token *preprocess2(Token *tok) {
  Token head = {};
  Token *cur = &head;

  while (tok->kind != TK_EOF) {
    // Expand macros for identifiers
    if (tok->kind == TK_IDENT && !is_hash(tok)) {
      Macro *m = find_macro(tok);
      if (m) {
        // Replace with macro body
        Token *body = copy_token_list(m->body);
        if (body) {
          tok = append(body, tok->next);
        } else {
          tok = tok->next;
        }
        continue;
      }
    }

    // Pass through if it is not a "#".
    if (!is_hash(tok)) {
      cur = cur->next = tok;
      tok = tok->next;
      continue;
    }

    tok = tok->next;

    // #include
    if (equal(tok, "include")) {
      tok = tok->next;

      if (tok->kind != TK_STR)
        error_tok(tok, "expected a filename");

      char *contents = read_file(tok->str);
      if (!contents)
        error_tok(tok, "file not found: %s", tok->str);
      Token *tok2 = tokenize(contents);
      if (!tok2)
        error_tok(tok, "failed to tokenize included file");
      tok = append(tok2, tok->next);
      continue;
    }

    // #define
    if (equal(tok, "define")) {
      tok = tok->next;
      if (tok->kind != TK_IDENT)
        error_tok(tok, "macro name must be an identifier");

      char *name = xstrndup(tok->loc, tok->len);
      tok = tok->next;

      // Read the macro body (rest of line)
      Token *body = read_line(tok, &tok);
      add_macro(name, body);
      continue;
    }

    // #undef - just skip the line
    if (equal(tok, "undef")) {
      tok = skip_line(tok->next);
      continue;
    }

    // #ifdef / #ifndef / #if / #else / #elif / #endif - skip for now
    if (equal(tok, "ifdef") || equal(tok, "ifndef") || 
        equal(tok, "if") || equal(tok, "else") || 
        equal(tok, "elif") || equal(tok, "endif")) {
      tok = skip_line(tok->next);
      continue;
    }

    // `#`-only line is legal. It's called a null directive.
    if (tok->at_bol)
      continue;

    error_tok(tok, "invalid preprocessor directive");
  }

  cur->next = tok;
  return head.next;
}

// Entry point function of the preprocessor.
Token *preprocess(Token *tok) {
  tok = preprocess2(tok);
  convert_keywords(tok);
  return tok;
}
