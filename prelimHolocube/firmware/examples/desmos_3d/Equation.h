#pragma once
/*
 * Equation: public API
 *
 * Variables
 *   std::vector<Symbol> tokens   raw symbols entered by the user
 *   std::vector<Item>   postfix  compiled RPN form (built by compile())
 *   bool                valid    true only if the last compile() succeeded
 *
 * Constructors
 *   Equation()                              empty; set tokens, then call compile()
 *   Equation(std::vector<Symbol> _tokens)   copies tokens and compiles immediately
 *
 * Methods
 *   bool  compile()                         tokens -> postfix; returns false if malformed
 *   float input(float x, float y, float z) const  evaluate; NAN if malformed or evaluation fails
 *   float input(V r) const                  same, for any type with .x .y .z (e.g. Vec3)
 *
 * Static helpers
 *   static bool isDigit(Symbol s)           ZERO..NINE
 *   static bool isFunc(Symbol s)            SIN, COS, TAN, LN, LOG_10
 *   static int  prec(const Item& it)        operator precedence (internal)
 *   static float ipow(float a, float b)     a^b; fast path for small whole-number exponents
 *
 * Internal (public only because this is a struct; don't call directly)
 *   bool compileImpl()
 *   void pushBinary(const Item& op, std::vector<Item>& ops)
 */
#include <vector>
#include <math.h>

enum Symbol {
  X, Y, Z,
  ZERO, ONE, TWO, THREE, FOUR, FIVE, SIX, SEVEN, EIGHT, NINE,   // must stay contiguous
  PLUS, MINUS, MULT, DIV, PWROF,
  EQUAL, DOT,
  OPEN_PARENS, CLOSE_PARENS,
  CONST_E, CONST_PI,
  SIN, COS, TAN,
  LN, LOG_10
};

// Stage-1 output: one meaningful item (a whole number, a variable, an operator, ...)
enum ItemKind { K_NUM, K_VAR, K_OP, K_NEG, K_FUNC, K_LPAREN };

struct Item {
  ItemKind kind;
  Symbol sym;   // which variable / operator (unused for numbers and parens)
  float value;  // only used when kind == K_NUM
};

struct Equation {
  std::vector<Symbol> tokens;  // raw symbols entered by the user
  std::vector<Item> postfix;   // compiled form (RPN), built by compile()

  bool valid = false;          // true only if the last compile() succeeded

  Equation() { postfix.reserve(64); }

  // Compiles immediately; check with valid, or just test input() for NAN.
  Equation(std::vector<Symbol> _tokens) {
    tokens = _tokens;
    postfix.reserve(64);
    compile();
  }

  static bool isDigit(Symbol s) { return s >= ZERO && s <= NINE; }
  static bool isFunc(Symbol s)  { return s >= SIN && s <= LOG_10; }

  static int prec(const Item& it) {
    if (it.kind == K_NEG) return 3;  // -x^2 = -(x^2), but -x*y = (-x)*y
    switch (it.sym) {
      case EQUAL: return 0;
      case PLUS: case MINUS: return 1;
      case MULT: case DIV: return 2;
      case PWROF: return 4;
      default: return -1;
    }
  }

  // Stages 1 + 2: tokens -> postfix. Call once when input is finished.
  // Returns false on malformed input.
  bool compile() {
    valid = compileImpl();
    if (!valid) postfix.clear();
    return valid;
  }

  bool compileImpl() {
    postfix.clear();
    std::vector<Item> ops;
    ops.reserve(32);

    bool prevValue = false;  // previous item was a number, variable, or ')'
    size_t i = 0, n = tokens.size();

    while (i < n) {
      Symbol s = tokens[i];

      // implicit multiplication: 2x, 2(x+1), (x)(y)
      bool startsValue = isDigit(s) || s == DOT || s == X || s == Y || s == Z ||
                         s == CONST_E || s == CONST_PI || s == OPEN_PARENS || isFunc(s);
      if (prevValue && startsValue) pushBinary({K_OP, MULT, 0}, ops);

      if (isDigit(s) || s == DOT) {
        // group digits: ONE, TWO, DOT, FIVE -> 12.5
        float val = 0, scale = 0;
        while (i < n && (isDigit(tokens[i]) || tokens[i] == DOT)) {
          if (tokens[i] == DOT) {
            if (scale != 0) return false;
            scale = 1;
          } else {
            int d = tokens[i] - ZERO;
            if (scale == 0) val = val * 10 + d;
            else { scale /= 10; val += d * scale; }
          }
          i++;
        }
        postfix.push_back({K_NUM, ZERO, val});
        prevValue = true;
        continue;
      }

      switch (s) {
        case X: case Y: case Z:
          postfix.push_back({K_VAR, s, 0});
          prevValue = true;
          break;
        case CONST_E:
          postfix.push_back({K_NUM, ZERO, 2.71828182846f});
          prevValue = true;
          break;
        case CONST_PI:
          postfix.push_back({K_NUM, ZERO, 3.14159265359f});
          prevValue = true;
          break;
        case PLUS: case MINUS:
          if (!prevValue) {
            if (s == MINUS) ops.push_back({K_NEG, MINUS, 0});  // unary minus
          } else {
            pushBinary({K_OP, s, 0}, ops);
          }
          prevValue = false;
          break;
        case MULT: case DIV: case PWROF: case EQUAL:
          if (!prevValue) return false;
          pushBinary({K_OP, s, 0}, ops);
          prevValue = false;
          break;
        case OPEN_PARENS:
          ops.push_back({K_LPAREN, s, 0});
          prevValue = false;
          break;
        case CLOSE_PARENS:
          while (!ops.empty() && ops.back().kind != K_LPAREN) {
            postfix.push_back(ops.back());
            ops.pop_back();
          }
          if (ops.empty()) return false;  // no matching '('
          ops.pop_back();
          if (!ops.empty() && ops.back().kind == K_FUNC) {  // sin( ... ) -> emit sin
            postfix.push_back(ops.back());
            ops.pop_back();
          }
          prevValue = true;
          break;
        default:
          if (isFunc(s)) {  // functions must be followed by '('
            if (i + 1 >= n || tokens[i + 1] != OPEN_PARENS) return false;
            ops.push_back({K_FUNC, s, 0});
            prevValue = false;
          } else {
            return false;
          }
      }
      i++;
    }

    while (!ops.empty()) {
      if (ops.back().kind == K_LPAREN) return false;  // unclosed '('
      postfix.push_back(ops.back());
      ops.pop_back();
    }
    return !postfix.empty();
  }

  // '^' is right-associative; everything else is left-associative.
  void pushBinary(const Item& op, std::vector<Item>& ops) {
    int p = prec(op);
    bool rightAssoc = (op.sym == PWROF);
    while (!ops.empty() && (ops.back().kind == K_OP || ops.back().kind == K_NEG)) {
      int tp = prec(ops.back());
      if (tp > p || (tp == p && !rightAssoc)) {
        postfix.push_back(ops.back());
        ops.pop_back();
      } else break;
    }
    ops.push_back(op);
  }

  // Stage 3: evaluate postfix. Fast; call per point.
  // Returns NAN if the equation is malformed (compile failed / never compiled)
  // or if evaluation fails. Test the result with isnan().
  float input(float x, float y, float z) const {
    if (!valid) return NAN;
    const int CAP = 32;
    float st[CAP];
    int sp = 0;

    for (size_t i = 0; i < postfix.size(); i++) {
      const Item& it = postfix[i];
      switch (it.kind) {
        case K_NUM: if (sp >= CAP) return NAN; st[sp++] = it.value; break;
        case K_VAR: if (sp >= CAP) return NAN;
                    st[sp++] = (it.sym == X) ? x : (it.sym == Y) ? y : z; break;
        case K_NEG: if (sp < 1) return NAN; st[sp - 1] = -st[sp - 1]; break;
        case K_FUNC: {
          if (sp < 1) return NAN;
          float v = st[sp - 1];
          switch (it.sym) {
            case SIN:    v = sinf(v); break;
            case COS:    v = cosf(v); break;
            case TAN:    v = tanf(v); break;
            case LN:     v = logf(v); break;
            case LOG_10: v = log10f(v); break;
            default: return NAN;
          }
          st[sp - 1] = v;
          break;
        }
        case K_OP: {
          if (sp < 2) return NAN;
          float b = st[--sp], a = st[sp - 1], r = 0;
          switch (it.sym) {
            case PLUS:  r = a + b; break;
            case MINUS: r = a - b; break;
            case MULT:  r = a * b; break;
            case DIV:   r = a / b; break;
            case PWROF: r = ipow(a, b); break;
            case EQUAL: r = a - b; break;  // "left = right" -> left - right
            default: return NAN;
          }
          st[sp - 1] = r;
          break;
        }
        default: return NAN;
      }
    }
    return (sp == 1) ? st[0] : NAN;
  }

  template <typename V>
  float input(V r) const { return input(r.x, r.y, r.z); }  // works with your Vec3

  // a^b: plain multiplication for small whole-number exponents (x^2, y^3, x^-1), which is
  // much faster than powf; anything else (x^0.5, x^y) falls back to powf.
  static float ipow(float a, float b) {
    if (b == (int)b && b >= -8 && b <= 8) {
      int n = (b < 0) ? -(int)b : (int)b;
      float r = 1;
      for (int i = 0; i < n; i++) r *= a;
      return (b < 0) ? 1 / r : r;
    }
    return powf(a, b);
  }
};
