// A photon detected by a SiPM starts an avalanche in one microcell.
// Optical crosstalk: Light emitted by this avalanche can trigger other cells. The signal then
// increases, but so do its fluctuations.
// This script can be used to compare different crosstalk models and compare the simulation results with expectations.
//
// Load SipmCrosstalkTester.json example, run optical simulation, then run this script.
// Important: Change only the crosstalk models/parameters, Flood Number and constant photons per bomb!
// Keep geometry, source position/cone, sensor properties and output options unchanged (due to assumptions in this script).

// Read the configuration saved by the simulation and its event-by-event signals.
var runSettings = config.getConfig().PhotonSim.Run;
var outputDirectory = runSettings.OutputDirectory;
var savedConfig = core.loadObject(outputDirectory + "/" + runSettings.FileNameConfig);
var signals = core.loadNumericArray(outputDirectory + "/" + savedConfig.PhotonSim.Run.FileNameSensorSignals);
var photonsPerBomb = savedConfig.PhotonSim.PhotonBombs.PhotonsPerBomb.FixedNumber;
if (!signals.length || signals.length !== savedConfig.PhotonSim.PhotonBombs.Flood.Number)
    core.abort("Run the optical simulation first!");

// Approximate the narrow cone as uniform illumination of a circular area.
// Each photon has probability q = sensor area / illuminated area of hitting a sensor.
// PDE is 100%, and we neglect pixel saturation in the analytical prediction.
var coneRadius = 300 * Math.tan(3 * Math.PI / 180); // mm
var hitProbability = 36 / (Math.PI * coneRadius * coneRadius);

var basketGroup = "Crosstalk" + Date.now();
grwin.setStatPanelVisible(false);
grwin.addGroupToBasket(basketGroup);
core.print("Events:", signals.length, "photons per bomb:", photonsPerBomb,
           "expected incident photons per sensor:", photonsPerBomb*hitProbability);
core.print("Sensor: simulated mean / SD; Gaussian reference mean / SD");
for (var iSensor = 0; iSensor < 5; iSensor++)
{
    var crosstalk = savedConfig.Sensors.Models[iSensor].PromptCrosstalk;

    // Mean and variance of the total avalanches caused by ONE detected photon,
    // including the initial avalanche. Without crosstalk the multiplicity is 1
    var meanMultiplicity = 1, varianceMultiplicity = 0, hasReference = true;
    if (crosstalk.Model === "Linear")
    {
        // Geometric multiplicity: each avalanche can trigger one more
        meanMultiplicity = 1 / (1 - crosstalk.LinearProbability);
        varianceMultiplicity = crosstalk.LinearProbability * meanMultiplicity*meanMultiplicity;
    }
    else if (crosstalk.Model === "Borel")
    {
        // Poisson number of offspring per avalanche. P(no offspring) = exp(-offspringMean)
        var offspringMean = -Math.log1p(-crosstalk.BorelProbability);
        meanMultiplicity = 1 / (1 - offspringMean);
        varianceMultiplicity = offspringMean*meanMultiplicity*meanMultiplicity*meanMultiplicity;
    }
    else if (crosstalk.Model === "FourNeighbours")
    {
        // Approximate the spatial cascade by a tree: four possible neighbours of
        // the initial cell, three for each descendant (excluding its parent -> it is already triggered!).
        // Ignore edges, loops and competing cascades. Valid only as an approximation
        // at low occupancy. Note that finite tree requires neighbourProbability < 1/3 !
        var neighbourProbability = crosstalk.FourNeighboursProbability;
        hasReference = neighbourProbability < 1/3;
        if (hasReference)
        {
            meanMultiplicity = 1 + 4*neighbourProbability/(1-3*neighbourProbability);
            varianceMultiplicity = 4*neighbourProbability*(1-neighbourProbability)/Math.pow(1-3*neighbourProbability,3);
        }
    }
    else if (crosstalk.Model === "Custom")
    {
        // Calculate moments directly from the user-defined multiplicities and weights
        var totalWeight = 0, weightedMultiplicity = 0, weightedMultiplicitySquared = 0;
        for (var iEntry = 0; iEntry < crosstalk.CustomMultiplicity.length; iEntry++)
        {
            var multiplicity = crosstalk.CustomMultiplicity[iEntry][0];
            var weight = crosstalk.CustomMultiplicity[iEntry][1];
            totalWeight += weight;
            weightedMultiplicity += weight*multiplicity;
            weightedMultiplicitySquared += weight*multiplicity*multiplicity;
        }
        meanMultiplicity = weightedMultiplicity/totalWeight;
        varianceMultiplicity = Math.max(0, weightedMultiplicitySquared/totalWeight - meanMultiplicity*meanMultiplicity);
    }

    // The number of incident photons per sensor is approximately binomial (N, q).
    // The signal is the sum of their independent avalanche multiplicities.
    // Its variance includes both multiplicity fluctuations and photon-count fluctuations
    var meanSignal = photonsPerBomb*hitProbability*meanMultiplicity;
    var sdSignal = Math.sqrt(photonsPerBomb*hitProbability*(varianceMultiplicity + (1-hitProbability)*meanMultiplicity*meanMultiplicity));

    var sensorSignals = [], maxSignal = 0;
    for (var iEvent = 0; iEvent < signals.length; iEvent++)
    {
        sensorSignals.push(signals[iEvent][iSensor]);
        maxSignal = Math.max(maxSignal, signals[iEvent][iSensor]);
    }
    var maxPlotSignal = Math.max(1, maxSignal, hasReference ? meanSignal + 5*sdSignal : 0);
    var binWidth = Math.max(1, Math.ceil(maxPlotSignal/200));
    var numBins = Math.floor(maxPlotSignal/binWidth)+1;
    hist.new1D("Signal", numBins, -0.5, numBins*binWidth-0.5);
    hist.fillArr("Signal", sensorSignals);
    hist.setTitle("Signal", "Sensor " + iSensor + ": " + crosstalk.Model + " (simulation)");
    hist.setAxisTitles("Signal", "Signal (avalanches)", "Events / bin");
    var statistics = hist.getStatistics("Signal");

    // With many independent contributions the central limit theorem suggests a
    // Gaussian signal distribution. Use the theoretical mean and SD (not a fit).
    // This approximation can be poor at low light levels or for broad, asymmetric
    // multiplicity distributions. At higher occupancy, pixel saturation matters too.
    // Multiply the Gaussian density by event count and bin width to match the histogram.
    if (hasReference && sdSignal > 0)
    {
        var peakHeight = signals.length*binWidth/(sdSignal*Math.sqrt(2*Math.PI));
        var histogramData = hist.getData("Signal");
        for (var iBin = 0; iBin < histogramData.length; iBin++)
            peakHeight = Math.max(peakHeight, histogramData[iBin][1]);
        hist.setMaximum("Signal", 1.15*peakHeight);
    }
    hist.draw("Signal", "HIST");
    if (hasReference && sdSignal > 0)
    {
        var referencePoints = [];
        for (var iPoint = 0; iPoint <= 400; iPoint++)
        {
            var signal = -0.5 + iPoint*numBins*binWidth/400;
            referencePoints.push([signal, signals.length*binWidth/(sdSignal*Math.sqrt(2*Math.PI))*Math.exp(-0.5*Math.pow((signal-meanSignal)/sdSignal,2))]);
        }
        graph.new1D("Reference"); graph.addPoints("Reference", referencePoints);
        graph.setTitle("Reference", crosstalk.Model === "FourNeighbours" ? "Tree + Gaussian approx." : "Gaussian approximation");
        graph.setLineProperties("Reference", 2, 1, 2);
        graph.draw("Reference", "L SAME");
        grwin.addLegend(0.55,0.75,0.89,0.89,"");
    }
    grwin.addToBasket("Sensor" + iSensor + crosstalk.Model, basketGroup);
    core.print(iSensor, crosstalk.Model, statistics[1].toFixed(2), "/", statistics[2].toFixed(2), ";",
               hasReference ? meanSignal.toFixed(2) + " / " + sdSignal.toFixed(2) : "tree approximation unavailable (p >= 1/3)");
}
