#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "world/tile_data.h"

enum class EconomyMode : uint8_t {
	Sandbox = 0,     // Non-finance (default until Game Menu exists)
	Minimal = 1,     // Treasury + costs + flat tax + automatic upkeep
	FullFinance = 2, // Full municipal finance: R/C/I taxes, dept sliders, bonds, bankruptcy
	Count = 3
};

inline const char *economyModeName(EconomyMode mode) {
	switch (mode) {
		case EconomyMode::Sandbox:
			return "SANDBOX";
		case EconomyMode::Minimal:
			return "MINIMAL";
		case EconomyMode::FullFinance:
			return "FINANCE";
		case EconomyMode::Count:
			break;
	}
	return "SANDBOX";
}

enum class BudgetDept : uint8_t {
	None = 0,
	Power = 1,
	Water = 2,
	Police = 3,
	Fire = 4,
	Health = 5,
	Education = 6,
	Parks = 7,
	Roads = 8,
	Count = 9
};

inline const char *budgetDeptName(BudgetDept dept) {
	switch (dept) {
		case BudgetDept::None: return "General";
		case BudgetDept::Power: return "Power";
		case BudgetDept::Water: return "Water";
		case BudgetDept::Police: return "Police";
		case BudgetDept::Fire: return "Fire";
		case BudgetDept::Health: return "Health";
		case BudgetDept::Education: return "Educ";
		case BudgetDept::Parks: return "Parks";
		case BudgetDept::Roads: return "Roads";
		case BudgetDept::Count: break;
	}
	return "General";
}

struct BondLoan {
	double principal = 0.0;
	double remaining = 0.0;
	float monthlyInterestRate = 0.01f;
	int monthsRemaining = 0;

	double monthlyPayment() const {
		if (monthsRemaining <= 0 || remaining <= 0.0)
			return 0.0;
		double principalPart = remaining / static_cast<double>(monthsRemaining);
		double interestPart = remaining * static_cast<double>(monthlyInterestRate);
		return principalPart + interestPart;
	}
};

struct EconomyConfig {
	double startingTreasury = 25000.0;
	float flatTaxRate = 0.07f;
	float minTaxRate = 0.00f;
	float maxTaxRate = 0.20f;
	float minFunding = 0.00f;
	float maxFunding = 1.50f;

	// Base monthly taxable economic value per active occupant/job (multiplied by tax rate)
	double resTaxBase = 12.0;
	double comTaxBase = 16.0;
	double indTaxBase = 14.0;

	double pipeBuildCost = 5.0;
	double bulldozeCostPerTile = 5.0;
	double bankruptcyThreshold = -5000.0;
	double bailoutGrant = 10000.0;
	int maxActiveLoans = 3;
};

struct MonthlyLedger {
	double taxResidential = 0.0;
	double taxCommercial = 0.0;
	double taxIndustrial = 0.0;

	double upkeepPower = 0.0;
	double upkeepWater = 0.0;
	double upkeepCivics = 0.0;
	double upkeepRoads = 0.0;
	double loanPayments = 0.0;

	double totalIncome() const {
		return taxResidential + taxCommercial + taxIndustrial;
	}
	double totalExpenses() const {
		return upkeepPower + upkeepWater + upkeepCivics + upkeepRoads + loanPayments;
	}
	double netCashflow() const {
		return totalIncome() - totalExpenses();
	}
};

struct EconomyState {
	static constexpr size_t kDeptCount = static_cast<size_t>(BudgetDept::Count);

	EconomyMode mode = EconomyMode::Sandbox;
	EconomyConfig config{};
	double treasury = 25000.0;

	float taxRateRes = 0.07f;
	float taxRateCom = 0.07f;
	float taxRateInd = 0.07f;

	std::array<float, kDeptCount> deptFunding{};
	std::vector<BondLoan> loans;
	MonthlyLedger lastLedger{};

	bool bankrupt = false;
	int bailoutsUsed = 0;

	EconomyState() {
		reset(EconomyMode::Sandbox);
	}

	void reset(EconomyMode initialMode = EconomyMode::Sandbox);
	void setMode(EconomyMode newMode);
	void cycleMode();

	bool isFinanceEnabled() const { return mode != EconomyMode::Sandbox; }

	float effectiveTaxRate(ZoneType zt) const;
	void setTaxRate(ZoneType zt, float rate);

	float getDepartmentFunding(BudgetDept dept) const;
	void setDepartmentFunding(BudgetDept dept, float level);

	// Demand multiplier from tax rates (neutral 1.0 in Sandbox)
	float taxDemandModifier(ZoneType zt) const;

	bool canAfford(double cost) const;
	bool spend(double cost);
	void credit(double amount);

	bool issueBond(double amount, int termMonths = 24, float monthlyRate = 0.01f);
	bool repayBond(double amount);
	double totalDebt() const;
	bool triggerBailout();

	// Syncs department funding sliders onto all placed map plops
	void applyDepartmentFunding();

	// Computes monthly taxes, upkeep, and loan service; updates treasury if finance enabled
	void stepMonthly();
};
