/**
 * Name: Philip Marino
 * Date: October 14, 2026
 * Synopsis: Unit tests for the branch target buffer. Verifies that the
 *           table is keyed on the branch PC, that a PC not in the table
 *           reads back the -bpD default, that -bp 0 turns prediction off,
 *           that a row handed from one branch to another starts over at
 *           the default, and that the 2-bit history behaves as a shift
 *           register rather than a saturating counter.
 */

#include "../src/branch_predictor.cpp"

#include <cstdint>
#include <iostream>

static uint32_t failures = 0;

static void check(bool condition, const char *label)
{
    if (condition)
    {
        std::cout << "PASS: " << label << "\n";
    }
    else
    {
        std::cout << "FAIL: " << label << "\n";
        failures += 1;
    }
}

static void test_prediction_comes_from_the_upper_bit()
{
    BranchPredictor predictor(64, 0);
    uint32_t pc = 0x1000;

    // 00 and 01 are not taken, 10 and 11 are
    check(!predictor.predicts_taken(pc), "a history of 00 predicts not taken");

    predictor.update(pc, true); // 01
    check(!predictor.predicts_taken(pc), "01 still predicts not taken");

    predictor.update(pc, true); // 11
    check(predictor.predicts_taken(pc), "11 predicts taken");

    predictor.update(pc, false); // 10
    check(predictor.predicts_taken(pc), "10 still predicts taken");

    predictor.update(pc, false); // 00
    check(!predictor.predicts_taken(pc), "and 00 goes back to not taken");
}

static void test_disabled_predictor_says_not_taken()
{
    // even with a default that would read as taken, no table means no
    // prediction
    BranchPredictor predictor(0, 3);

    check(!predictor.predicts_taken(0x1000), "a disabled predictor predicts not taken");
}

static void test_defaults_to_the_bpd_value()
{
    // -bpD can be 0, 1, 2, or 3, and an unseen branch reads back whichever
    // one the machine was configured with.
    BranchPredictor zero(64, 0);
    check(zero.predict(0x1000) == 0, "an unseen branch reads back a default of 0");

    BranchPredictor one(64, 1);
    check(one.predict(0x1000) == 1, "an unseen branch reads back a default of 1");

    BranchPredictor two(64, 2);
    check(two.predict(0x1000) == 2, "an unseen branch reads back a default of 2");

    BranchPredictor three(64, 3);
    check(three.predict(0x1000) == 3, "an unseen branch reads back a default of 3");
}

static void test_default_is_masked_to_two_bits()
{
    BranchPredictor predictor(64, 0xFF);
    check(predictor.predict(0x1000) <= 3, "a default larger than two bits is masked down");
}

static void test_bp_zero_disables_prediction()
{
    BranchPredictor predictor(0, 2);

    check(!predictor.is_enabled(), "a table with no rows is disabled");
    check(predictor.row_count() == 0, "and holds no rows");

    // Updating a disabled predictor does nothing, and every lookup still
    // reads back the default.
    predictor.update(0x1000, true);
    predictor.update(0x1000, true);

    check(predictor.predict(0x1000) == 2, "a disabled predictor always reads the default");
}

static void test_row_count_comes_from_bp()
{
    BranchPredictor small(16, 0);
    check(small.row_count() == 16, "a 16 row table has 16 rows");
    check(small.is_enabled(), "and is enabled");

    BranchPredictor big(64, 0);
    check(big.row_count() == 64, "a 64 row table has 64 rows");
}

static void test_history_is_remembered_per_pc()
{
    BranchPredictor predictor(64, 0);

    predictor.update(0x1000, true);

    check(predictor.predict(0x1000) == 1, "a taken branch shifts a 1 into its history");
    check(predictor.predict(0x2000) == 0, "another branch is unaffected");
}

static void test_shift_register_behavior()
{
    BranchPredictor predictor(64, 0);
    uint32_t pc = 0x1000;

    // Each outcome shifts in from the right, so the two bits hold the last
    // two outcomes with the most recent one in the low bit.
    predictor.update(pc, true);
    check(predictor.predict(pc) == 0x1, "taken gives 01");

    predictor.update(pc, true);
    check(predictor.predict(pc) == 0x3, "taken twice gives 11");

    predictor.update(pc, false);
    check(predictor.predict(pc) == 0x2, "not taken after that gives 10");

    predictor.update(pc, false);
    check(predictor.predict(pc) == 0x0, "not taken twice gives 00");

    predictor.update(pc, true);
    check(predictor.predict(pc) == 0x1, "and taken again gives 01");
}

static void test_history_never_grows_past_two_bits()
{
    BranchPredictor predictor(64, 3);
    uint32_t pc = 0x1000;

    // Shifting in ten taken outcomes must not push the value past 3.
    for (uint32_t i = 0; i < 10; i += 1)
    {
        predictor.update(pc, true);
    }

    check(predictor.predict(pc) == 0x3, "a run of taken branches saturates at 11");
}

static void test_shift_register_is_not_a_saturating_counter()
{
    BranchPredictor predictor(64, 0);
    uint32_t pc = 0x1000;

    // A saturating counter would climb 0, 1, 2 here and a single not-taken
    // would only step it back down by one. A shift register throws the old
    // outcome out entirely.
    predictor.update(pc, true);
    predictor.update(pc, true);
    check(predictor.predict(pc) == 0x3, "two taken outcomes fill both bits");

    predictor.update(pc, false);
    check(predictor.predict(pc) == 0x2, "one not taken shifts the older outcome up");

    predictor.update(pc, false);
    check(predictor.predict(pc) == 0x0, "a second not taken clears it completely");
}

static void test_different_pcs_use_different_rows()
{
    BranchPredictor predictor(64, 0);

    // Consecutive instructions are four bytes apart, so these land in
    // different rows rather than all colliding on one.
    predictor.update(0x1000, true);
    predictor.update(0x1004, false);
    predictor.update(0x1008, true);

    check(predictor.predict(0x1000) == 1, "the first branch keeps its history");
    check(predictor.predict(0x1004) == 0, "the second keeps its own");
    check(predictor.predict(0x1008) == 1, "the third keeps its own");
}

static void test_collision_replaces_the_old_entry()
{
    // With 16 rows, PCs four bytes apart cycle every 64 bytes, so these two
    // land in the same row.
    BranchPredictor predictor(16, 0);

    uint32_t first = 0x1000;
    uint32_t second = 0x1040;

    predictor.update(first, true);
    predictor.update(first, true);
    check(predictor.predict(first) == 0x3, "the first branch builds up a history");

    // The second branch takes the row over. It starts from the default and
    // shifts its own outcome in, rather than inheriting what was there.
    predictor.update(second, true);
    check(predictor.predict(second) == 0x1, "the new branch starts from the default");

    // The branch that lost the row is no longer in the table, so it reads
    // back the default.
    check(predictor.predict(first) == 0x0, "the old branch falls back to the default");
}

static void test_collision_keeps_the_default_it_was_given()
{
    BranchPredictor predictor(16, 2);

    uint32_t first = 0x1000;
    uint32_t second = 0x1040;

    predictor.update(first, false);
    predictor.update(second, false);

    // The new entry starts at the default of 2 (binary 10), then a not
    // taken outcome shifts it to 00.
    check(predictor.predict(second) == 0x0, "a replaced row starts at -bpD before shifting");
}

static void test_an_address_of_zero_is_not_a_false_match()
{
    BranchPredictor predictor(64, 1);

    // Row 0 starts out empty. A lookup of PC 0 must read the default
    // rather than matching an untouched row that happens to hold zero.
    check(predictor.predict(0) == 1, "an empty row does not match PC 0");

    predictor.update(0, true);
    check(predictor.predict(0) == 3, "once PC 0 is in the table it keeps its own history");
}

static void test_low_two_bits_of_the_pc_are_not_used_for_indexing()
{
    BranchPredictor predictor(4, 0);

    // Instructions are four bytes apart, so four branches in a row should
    // fill all four rows of this table rather than piling into one.
    predictor.update(0x1000, true);
    predictor.update(0x1004, true);
    predictor.update(0x1008, true);
    predictor.update(0x100C, true);

    bool all_kept = predictor.predict(0x1000) == 1 &&
                    predictor.predict(0x1004) == 1 &&
                    predictor.predict(0x1008) == 1 &&
                    predictor.predict(0x100C) == 1;

    check(all_kept, "four consecutive branches fill four rows without colliding");
}

static void test_predictors_are_independent()
{
    BranchPredictor hart0(64, 0);
    BranchPredictor hart1(64, 0);

    hart0.update(0x1000, true);
    hart0.update(0x1000, true);

    check(hart0.predict(0x1000) == 0x3, "one HART's predictor holds its own history");
    check(hart1.predict(0x1000) == 0x0, "another HART's predictor is separate");
}

int main()
{
    test_defaults_to_the_bpd_value();
    test_prediction_comes_from_the_upper_bit();
    test_disabled_predictor_says_not_taken();
    test_default_is_masked_to_two_bits();
    test_bp_zero_disables_prediction();
    test_row_count_comes_from_bp();
    test_history_is_remembered_per_pc();
    test_shift_register_behavior();
    test_history_never_grows_past_two_bits();
    test_shift_register_is_not_a_saturating_counter();
    test_different_pcs_use_different_rows();
    test_collision_replaces_the_old_entry();
    test_collision_keeps_the_default_it_was_given();
    test_an_address_of_zero_is_not_a_false_match();
    test_low_two_bits_of_the_pc_are_not_used_for_indexing();
    test_predictors_are_independent();

    if (failures == 0)
    {
        std::cout << "\nAll tests passed.\n";
        return 0;
    }

    std::cout << "\n"
              << failures << " test(s) failed.\n";
    return 1;
}