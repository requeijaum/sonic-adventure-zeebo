/* Plugin do GCC para o Zeebo: refaz, em ARM sem FMA, a contracao que o GCC faz com -ffp-contract=on onde ha FMA.
 *
 * Com -ffp-contract=on o front end do C junta `a*b + c` numa so expressao em `.FMA`, mas so se o alvo tem a
 * instrucao. O ARM11 nao tem, entao o produto e a soma ficam separados. Este passe roda logo depois de montar
 * o CFG (antes do SSA), onde o produto de uma expressao ainda e um temporario artificial do gimplificador
 * (`D.n = a * b`); um produto guardado numa variavel do usuario ou num ({ }) nao e artificial, e o passe o
 * deixa em paz, como o front end faz. A regra, medida no GCC 14 com -mfma:
 *   a*b + c, c + a*b      -> fma(a, b, c)
 *   a*b - c               -> fma(a, b, -c)
 *   c - a*b, -(a*b) + c   -> fma(-a, b, c)
 *   a*b + c*d             -> fma(a, b, c*d)   (o produto do primeiro operando)
 * O produto vira `fmaf`/`fma` (libcall no ARM). A semantica do fmaf quem da e o zrz.c. */
#include "gcc-plugin.h"
#include "config.h"
#include "system.h"
#include "coretypes.h"
#include "tree.h"
#include "tree-pass.h"
#include "gimple.h"
#include "gimple-iterator.h"
#include "basic-block.h"
#include "context.h"
#include "function.h"
#include "builtins.h"
#include "tree-core.h"
#include "tree-pretty-print.h"
#include <map>

int plugin_is_GPL_compatible;

namespace {

struct prod {
    tree a;
    tree b;
    bool neg;
    tree type;
};

const pass_data zfma_data = {
    GIMPLE_PASS, "zfma", OPTGROUP_NONE, TV_NONE, PROP_cfg, 0, 0, 0, 0,
};

static bool fe_temp(tree t)
{
    if (TREE_CODE(t) == SSA_NAME) {
        /* o gimplificador do -O ja entrega os temporarios como nomes SSA sem variavel */
        return SSA_NAME_VAR(t) == NULL_TREE || DECL_ARTIFICIAL(SSA_NAME_VAR(t));
    }
    return VAR_P(t) && DECL_ARTIFICIAL(t);
}


/* tipos do front end: o gimplificador do -O guarda os temporarios com o tipo `float` cru, mas o tipo que o GCC usa
 * para decidir se junta e o da expressao C, que carrega o typedef (Float). Reconstroi-se por bloco: constantes
 * sao float; variaveis e membros, o tipo declarado; uma conta de dois tipos iguais tem esse tipo, senao o float cru;
 * uma conversao de inteiro para real adota o tipo do outro operando (NULL = "ainda nao se sabe") */
typedef std::map<tree, tree> typemap;

static tree common_fe(tree a, tree b)
{
    if (a == NULL_TREE) {
        return b;
    }
    if (b == NULL_TREE) {
        return a;
    }
    if (a == b) {
        return a;
    }
    tree ma = TYPE_MAIN_VARIANT(a);
    tree mb = TYPE_MAIN_VARIANT(b);

    return TYPE_PRECISION(ma) >= TYPE_PRECISION(mb) ? ma : mb;
}

static tree operand_fe(tree op, typemap &ft)
{
    if (TREE_CODE(op) == SSA_NAME) {
        auto it = ft.find(op);

        if (it != ft.end()) {
            return it->second;
        }
        if (SSA_NAME_VAR(op) != NULL_TREE) {
            return TREE_TYPE(SSA_NAME_VAR(op));
        }
        return TREE_TYPE(op);
    }
    return TREE_TYPE(op);
}

class pass_zfma : public gimple_opt_pass {
public:
    pass_zfma(gcc::context *ctxt) : gimple_opt_pass(zfma_data, ctxt) {}

    unsigned int execute(function *fun) override
    {
        basic_block bb;

        FOR_EACH_BB_FN(bb, fun)
        {
            std::map<tree, prod> mp;
            typemap ft;

            for (gimple_stmt_iterator gsi = gsi_start_bb(bb); !gsi_end_p(gsi); gsi_next(&gsi)) {
                gimple *s = gsi_stmt(gsi);

                if (is_gimple_call(s) && gimple_call_lhs(s) != NULL_TREE && TREE_CODE(gimple_call_lhs(s)) == SSA_NAME &&
                    SCALAR_FLOAT_TYPE_P(TREE_TYPE(gimple_call_lhs(s))) && gimple_call_fntype(s) != NULL_TREE) {
                    ft[gimple_call_lhs(s)] = TREE_TYPE(gimple_call_fntype(s));
                    continue;
                }
                if (!is_gimple_assign(s)) {
                    continue;
                }
                tree lhs = gimple_assign_lhs(s);
                tree type = TREE_TYPE(lhs);
                enum tree_code code = gimple_assign_rhs_code(s);

                if (!SCALAR_FLOAT_TYPE_P(type)) {
                    continue;
                }
                if (TREE_CODE(lhs) == SSA_NAME) {
                    tree r1 = gimple_assign_rhs1(s);

                    switch (get_gimple_rhs_class(code)) {
                    case GIMPLE_BINARY_RHS:
                        ft[lhs] = common_fe(operand_fe(r1, ft), operand_fe(gimple_assign_rhs2(s), ft));
                        break;
                    case GIMPLE_UNARY_RHS:
                        if (code == NEGATE_EXPR || code == ABS_EXPR) {
                            ft[lhs] = operand_fe(r1, ft);
                        } else if (code == FLOAT_EXPR) {
                            ft[lhs] = NULL_TREE;
                        } else {
                            ft[lhs] = TREE_TYPE(r1) != NULL_TREE && SCALAR_FLOAT_TYPE_P(TREE_TYPE(r1)) ? operand_fe(r1, ft) : NULL_TREE;
                        }
                        break;
                    default:
                        ft[lhs] = TREE_TYPE(r1);
                        break;
                    }
                }
                if (code == MULT_EXPR) {
                    /* o front end ja dobrou x * 1.0F em x e x * -1.0F em -x antes de ver a soma */
                    bool trivial = false;
                    for (int k = 0; k < 2; k++) {
                        tree o = k == 0 ? gimple_assign_rhs1(s) : gimple_assign_rhs2(s);

                        if (TREE_CODE(o) == REAL_CST &&
                            (real_equal(&TREE_REAL_CST(o), &dconst1) || real_equal(&TREE_REAL_CST(o), &dconstm1))) {
                            trivial = true;
                        }
                    }
                    if (fe_temp(lhs) && !trivial) {
                        mp[lhs] = {gimple_assign_rhs1(s), gimple_assign_rhs2(s), false, type};
                    }
                    continue;
                }
                if (code == NEGATE_EXPR) {
                    auto it = mp.find(gimple_assign_rhs1(s));

                    if (it != mp.end() && fe_temp(lhs)) {
                        mp[lhs] = {it->second.a, it->second.b, !it->second.neg, it->second.type};
                    }
                    continue;
                }
                if (code != PLUS_EXPR && code != MINUS_EXPR) {
                    continue;
                }
                tree u = gimple_assign_rhs1(s);
                tree v = gimple_assign_rhs2(s);
                bool plus = code == PLUS_EXPR;
                tree a = NULL_TREE, b = NULL_TREE, c = NULL_TREE;
                bool negate_a = false, negate_c = false, found = false;

                /* o front end tenta o produto do primeiro operando e, se ele nao puder juntar, o do segundo. Um
                 * produto junta quando o tipo dele e o tipo da soma: o mesmo tipo do outro operando, ou o float cru
                 * (a soma de Float com float e float; Float * Float + 0.5F nao junta, Float * float + Float junta) */
                for (int pos = 0; pos < 2 && !found; pos++) {
                    tree x = pos == 0 ? u : v;
                    tree other = pos == 0 ? v : u;
                    auto it = mp.find(x);

                    if (it == mp.end()) {
                        continue;
                    }
                    tree tm = operand_fe(x, ft);
                    tree tc = operand_fe(other, ft);

                    if (tm != NULL_TREE && tc != NULL_TREE && tm != tc && TYPE_MAIN_VARIANT(tm) != tm) {
                        continue;
                    }
                    a = it->second.a;
                    b = it->second.b;
                    c = other;
                    if (pos == 0) {
                        /* x = sp*(a*b); r = x + other ou x - other */
                        negate_a = it->second.neg;
                        negate_c = !plus;
                    } else {
                        /* x = sp*(a*b); r = other + x ou other - x */
                        negate_a = plus ? it->second.neg : !it->second.neg;
                        negate_c = false;
                    }
                    found = true;
                }
                if (!found) {
                    continue;
                }
                gimple_seq pre = NULL;

                if (negate_a) {
                    tree n = create_tmp_reg(type, "zfma_na");
                    gimple *g = gimple_build_assign(n, NEGATE_EXPR, a);

                    gimple_set_location(g, gimple_location(s));
                    gimple_seq_add_stmt(&pre, g);
                    a = n;
                }
                if (negate_c) {
                    tree n = create_tmp_reg(type, "zfma_nc");
                    gimple *g = gimple_build_assign(n, NEGATE_EXPR, c);

                    gimple_set_location(g, gimple_location(s));
                    gimple_seq_add_stmt(&pre, g);
                    c = n;
                }
                enum built_in_function fn = TYPE_MODE(type) == TYPE_MODE(float_type_node) ? BUILT_IN_FMAF : BUILT_IN_FMA;

                if (TYPE_MODE(type) != TYPE_MODE(float_type_node) && TYPE_MODE(type) != TYPE_MODE(double_type_node)) {
                    continue;
                }
                tree decl = builtin_decl_explicit(fn);
                gcall *call = gimple_build_call(decl, 3, a, b, c);

                gimple_call_set_lhs(call, lhs);
                gimple_set_location(call, gimple_location(s));
                gsi_insert_seq_before(&gsi, pre, GSI_SAME_STMT);
                gsi_replace(&gsi, call, true);
            }
        }
        return 0;
    }
};

} // namespace

int plugin_init(struct plugin_name_args *info, struct plugin_gcc_version *ver)
{
    struct register_pass_info p;

    (void)ver;
    p.pass = new pass_zfma(g);
    p.reference_pass_name = "cfg";
    p.ref_pass_instance_number = 1;
    p.pos_op = PASS_POS_INSERT_AFTER;
    register_callback(info->base_name, PLUGIN_PASS_MANAGER_SETUP, NULL, &p);
    return 0;
}
