#include "sim/economy.h"

#include <cmath>
#include <unordered_set>

#include "sim/simulation.h"
#include "world/entities.h"
#include "world/game.h"

void EconomyState::reset(EconomyMode initialMode) {
	mode = initialMode;
	treasury = config.startingTreasury;
	taxRateRes = config.flatTaxRate;
	taxRateCom = config.flatTaxRate;
	taxRateInd = config.flatTaxRate;
	deptFunding.fill(1.0f);
	loans.clear();
	lastLedger = MonthlyLedger{};
	bankrupt = false;
	bailoutsUsed = 0;
}

void EconomyState::setMode(EconomyMode newMode) {
	if (newMode == EconomyMode::Count)
		return;
	mode = newMode;
	if (mode != EconomyMode::FullFinance) {
		bankrupt = false;
	}
	applyDepartmentFunding();
}

void EconomyState::cycleMode() {
	uint8_t next = (static_cast<uint8_t>(mode) + 1) % static_cast<uint8_t>(EconomyMode::Count);
	setMode(static_cast<EconomyMode>(next));
}

float EconomyState::effectiveTaxRate(ZoneType zt) const {
	if (mode == EconomyMode::Minimal)
		return config.flatTaxRate;
	switch (zt) {
		case ZoneType::Residential:
			return taxRateRes;
		case ZoneType::Commercial:
			return taxRateCom;
		case ZoneType::Industrial:
			return taxRateInd;
		case ZoneType::None:
			break;
	}
	return config.flatTaxRate;
}

void EconomyState::setTaxRate(ZoneType zt, float rate) {
	float clamped = std::clamp(rate, config.minTaxRate, config.maxTaxRate);
	switch (zt) {
		case ZoneType::Residential:
			taxRateRes = clamped;
			break;
		case ZoneType::Commercial:
			taxRateCom = clamped;
			break;
		case ZoneType::Industrial:
			taxRateInd = clamped;
			break;
		case ZoneType::None:
			break;
	}
}

float EconomyState::getDepartmentFunding(BudgetDept dept) const {
	if (mode != EconomyMode::FullFinance)
		return 1.0f;
	size_t idx = static_cast<size_t>(dept);
	if (idx >= kDeptCount)
		return 1.0f;
	return deptFunding[idx];
}

void EconomyState::setDepartmentFunding(BudgetDept dept, float level) {
	size_t idx = static_cast<size_t>(dept);
	if (idx >= kDeptCount)
		return;
	deptFunding[idx] = std::clamp(level, config.minFunding, config.maxFunding);
	applyDepartmentFunding();
}

float EconomyState::taxDemandModifier(ZoneType zt) const {
	if (mode == EconomyMode::Sandbox)
		return 1.0f;
	float rate = effectiveTaxRate(zt);
	// Neutral at 7% (0.07): lower taxes boost demand up to +35%, higher taxes depress down to 0.25x
	float delta = config.flatTaxRate - rate;
	return std::clamp(1.0f + delta * 5.0f, 0.25f, 1.35f);
}

bool EconomyState::canAfford(double cost) const {
	if (cost <= 0.0 || mode == EconomyMode::Sandbox)
		return true;
	return treasury >= cost;
}

bool EconomyState::spend(double cost) {
	if (cost <= 0.0 || mode == EconomyMode::Sandbox)
		return true;
	if (treasury < cost)
		return false;
	treasury -= cost;
	return true;
}

void EconomyState::credit(double amount) {
	if (amount <= 0.0 || mode == EconomyMode::Sandbox)
		return;
	treasury += amount;
}

bool EconomyState::issueBond(double amount, int termMonths, float monthlyRate) {
	if (mode != EconomyMode::FullFinance || amount <= 0.0 || termMonths <= 0)
		return false;
	if (static_cast<int>(loans.size()) >= config.maxActiveLoans)
		return false;

	BondLoan loan;
	loan.principal = amount;
	loan.remaining = amount;
	loan.monthlyInterestRate = std::max(0.0f, monthlyRate);
	loan.monthsRemaining = termMonths;
	loans.push_back(loan);
	treasury += amount;
	if (treasury > config.bankruptcyThreshold)
		bankrupt = false;
	return true;
}

bool EconomyState::repayBond(double amount) {
	if (mode != EconomyMode::FullFinance || amount <= 0.0 || loans.empty())
		return false;

	double paid = 0.0;
	for (auto it = loans.begin(); it != loans.end() && amount > 0.0;) {
		double pay = std::min({amount, it->remaining, treasury});
		if (pay <= 0.0)
			break;
		it->remaining -= pay;
		treasury -= pay;
		amount -= pay;
		paid += pay;
		if (it->remaining <= 0.01) {
			it = loans.erase(it);
		} else {
			++it;
		}
	}
	return paid > 0.0;
}

double EconomyState::totalDebt() const {
	double sum = 0.0;
	for (const BondLoan &l : loans) {
		sum += l.remaining;
	}
	return sum;
}

bool EconomyState::triggerBailout() {
	if (mode != EconomyMode::FullFinance || !bankrupt)
		return false;
	loans.clear();
	treasury = std::max(0.0, treasury) + config.bailoutGrant;
	bankrupt = false;
	bailoutsUsed++;
	return true;
}

void EconomyState::applyDepartmentFunding() {
	if (!tileMap)
		return;

	std::unordered_set<int> seen;
	int count = tileMapWidth * tileMapHeight;
	for (int i = 0; i < count; i++) {
		if (!tileMap[i].isPlop())
			continue;
		int pid = tileMap[i].getPlopId();
		if (!seen.insert(pid).second)
			continue;
		tileBase *inst = registry.getInstance(pid);
		plop *p = inst ? inst->getPlop() : nullptr;
		if (!p || p->utility.department == BudgetDept::None)
			continue;
		p->utility.funding = getDepartmentFunding(p->utility.department);
	}
}

void EconomyState::stepMonthly() {
	applyDepartmentFunding();

	MonthlyLedger ledger{};
	const CityStats &st = simulation.stats;

	// Tax revenues from active population and jobs
	ledger.taxResidential = static_cast<double>(st.population) * config.resTaxBase *
	                        static_cast<double>(effectiveTaxRate(ZoneType::Residential));
	ledger.taxCommercial = static_cast<double>(st.commercialPopulation) * config.comTaxBase *
	                       static_cast<double>(effectiveTaxRate(ZoneType::Commercial));
	ledger.taxIndustrial = static_cast<double>(st.industrialPopulation) * config.indTaxBase *
	                       static_cast<double>(effectiveTaxRate(ZoneType::Industrial));

	// Upkeep across all placed plops (scaled by department funding)
	if (tileMap) {
		std::unordered_set<int> seen;
		int count = tileMapWidth * tileMapHeight;
		for (int i = 0; i < count; i++) {
			if (!tileMap[i].isPlop())
				continue;
			int pid = tileMap[i].getPlopId();
			if (!seen.insert(pid).second)
				continue;
			tileBase *inst = registry.getInstance(pid);
			plop *p = inst ? inst->getPlop() : nullptr;
			if (!p || p->utility.monthlyCost <= 0.0f)
				continue;

			double cost = static_cast<double>(p->utility.monthlyCost) *
			              static_cast<double>(p->utility.funding);

			switch (p->utility.department) {
				case BudgetDept::Power:
					ledger.upkeepPower += cost;
					break;
				case BudgetDept::Water:
					ledger.upkeepWater += cost;
					break;
				case BudgetDept::Roads:
					ledger.upkeepRoads += cost;
					break;
				case BudgetDept::Police:
				case BudgetDept::Fire:
				case BudgetDept::Health:
				case BudgetDept::Education:
				case BudgetDept::Parks:
					ledger.upkeepCivics += cost;
					break;
				case BudgetDept::None:
				case BudgetDept::Count:
					break;
			}
		}
	}

	// Bond/loan monthly payments in FullFinance mode
	if (mode == EconomyMode::FullFinance) {
		auto it = loans.begin();
		while (it != loans.end()) {
			if (it->monthsRemaining <= 0 || it->remaining <= 0.0) {
				it = loans.erase(it);
				continue;
			}
			double payment = it->monthlyPayment();
			double principalPaid = it->remaining / static_cast<double>(it->monthsRemaining);
			ledger.loanPayments += payment;
			it->remaining = std::max(0.0, it->remaining - principalPaid);
			it->monthsRemaining--;
			if (it->monthsRemaining <= 0 || it->remaining <= 0.01) {
				it = loans.erase(it);
			} else {
				++it;
			}
		}
	}

	lastLedger = ledger;

	if (mode != EconomyMode::Sandbox) {
		treasury += ledger.netCashflow();
		if (mode == EconomyMode::FullFinance && treasury <= config.bankruptcyThreshold) {
			bankrupt = true;
		}
	}
}
