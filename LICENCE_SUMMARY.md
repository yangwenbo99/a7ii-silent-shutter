# Licence summary

> **This is a human-readable summary only. It is not legal licence text and does not create, expand, or limit any rights or obligations. The full licence controls if there is any difference.**

## Purpose and scope

This licence provides strong reciprocal, share-alike ("copyleft") conditions for software, datasets, and machine-learning models. Like the GNU AGPL, it applies both when material is distributed and when it is used to serve external users over a network.

It grants permissions under copyright, neighbouring rights, EU/UK *sui generis* database rights, and necessary patent claims, while also operating as an enforceable contract where model weights, adapters, or outputs are not protected by traditional copyright.

Purely private internal use and private internal modification within an organisation (and its affiliates/contractors acting solely on its behalf) do not trigger publication or source-disclosure duties.Rightsholders also remain free to separately dual-license their own original works if they hold all necessary independent rights to do so.

## Covered Material

“Covered Material” is a **contractual category**, not a legal assertion about copyright derivative-work status. It includes:

- material originally released under this licence;
- modifications, adaptations, and transformations of Covered Material;
- material incorporating Covered Material;
- Covered Models; and
- Covered Output.

Using Covered Material merely as a general-purpose software tool (such as an unmodified code editor, compiler, or training framework) does not make the resulting artefacts covered. Separate, independent works merely aggregated alongside Covered Material do not become covered unless they form part of the Required Materials needed to build, train, or run the covered work or service.

## Covered Models and training triggers

A machine-learning model becomes a **Covered Model** if:

- it was originally released under this licence;
- Covered Material or Covered Output was used as its training data or another substantial training input;
- it was fine-tuned, distilled, or otherwise trained from another Covered Model—including using a Covered Model’s weights, logits, predictions, activations, **RLHF/RLAIF reward or verifier signals, synthetic labels, or automated data-scoring/filtering decisions** to shape parameters or transfer capabilities; or
- it incorporates all or part of another Covered Model.

### Modular Adapter Exception (excluding fine-tuning APIs)
If a developer uses Covered Material to train a strictly separable modular parameter adapter (such as a LoRA) on top of an unmodified third-party base model, they do not have to relicense the third-party base model under this licence **if and only if**:
1. the full weights of that base model are publicly/freely downloadable for local execution by recipients (**closed or API-only fine-tuning services are excluded**);
2. the adapter weights remain cleanly separable;
3. full Model Source for the adapter (weights, training scripts, data disclosures, prompts, and exact base-model references) is released under this licence; and
4. the base model’s terms allow recipients to combine and use it with the covered adapter.

## Distribution and AGPL-style network use

Reciprocal obligations trigger in two ways:
1. **Conveying:** Distributing copies, weights, adapters, or code to third parties.
2. **Covered Network Provision:** Allowing **any third party** outside your organisation/affiliates to interact remotely over a computer network with **any Covered Model** (modified or unmodified) or with **modified non-model Covered Material**.

When either trigger occurs, you must:
- preserve copyright, database-right, attribution, and licence notices, and mark material modifications;
- **virally license downstream works:** license your modifications, Covered Models, and all purpose-built or controlled **Required Materials** (including training scripts, data pipelines, and model-serving orchestration code) under this licence, while ensuring any pre-existing third-party dependencies carry compatible open-source licences;
- impose no further contractual or technical/DRM restrictions;
- refrain from using corporate affiliates or concerted hand-offs to launder Covered Material or Covered Output into closed training runs; and
- give every recipient and every network user a prominent, accessible way to obtain the **Required Materials**.

## Output and anti-distillation rules

The licence protects ordinary end users while blocking bulk capability extraction and log-harvesting:

- **Independent User Output** is output generated for a specific user’s input and scenario that is neither Reproduction Output nor part of an Extraction Dataset. It is completely free of this licence for that user and downstream users of their work—carrying no attribution, share-alike, or disclosure obligations.
- **Reproduction Output** is covered when it reproduces Covered Material verbatim or recognisably beyond an insubstantial portion.
- **Extraction Datasets** are covered when outputs are generated via systematic/automated requests designed to reconstruct Covered Material or create training/distillation data, **or when user-interaction outputs are systematically logged, recorded, or aggregated (for example, by a hosting platform) and used to train a model**.

## Required Materials, data disclosures, and large files

For software, **Corresponding Source** includes all human-modifiable code, build scripts, interface definitions, and deployment scripts.

For a Covered Model or model network service, **Model Source** includes Corresponding Source plus:
- the actual served or distributed model weights/parameters (or adapter weights where the Adapter Exception applies) and architecture definitions;
- all training, fine-tuning, distillation, reward-modelling, data-filtering/cleaning, evaluation, and inference code, manifests, hyperparameters, training prompts, and available seeds;
- **production service materials**, including inference-time system prompts, prompt templates, tool/function definitions, guardrails, and agent/routing orchestration code needed to run a substantially equivalent model service; and
- **Training Data disclosures**:
  - **External Data** (available online) may be identified via a precise, versioned reference and retrieval criteria rather than mirrored—**provided that whenever you do not directly supply a free, unrestricted copy of the dataset yourself, you must also supply a Detailed Data Description**.
  - **Private Data** need not be disclosed in raw form (whether withheld voluntarily or due to privacy/confidentiality laws), **provided you supply a Detailed Data Description** (covering modalities, volume/token counts, source categories, preprocessing/filtering steps, mixing ratios, schemas, and structural statistics) along with the general nature of any legal restriction. Withholding Private Data never excuses withholding actual weights, code, or system prompts.

**Large binary delivery (over 500 GB):** Code, configs, prompts, and data descriptions must always be downloadable free of charge. If uncompressed binary artefacts (such as weights and hosted datasets) exceed **500 GB**, you may either host them for free via a reputable public hub or well-seeded peer-to-peer protocol (e.g., BitTorrent), or pass through no more than your actual, verifiable direct bandwidth/media costs on individual direct transfers.

## Enforcement, patents, and liability

- **Demands:** Source access must remain valid during distribution/service operation and for at least **3 years** afterwards, and demands from recipients, network users, or original authors must be fulfilled within **60 days**.
- **Termination and first-time cure:** Material breach terminates permissions automatically. First-time breaches are eligible for a **30-day automatic cure** upon notice; repeat breaches after a prior formal notice require written reinstatement from the rightsholder.
- **Patents & Liability:** Contributors grant a royalty-free patent licence with defensive termination against patent aggressors. All warranties are disclaimed and **all direct, indirect, consequential, and compute/output-related damages** are excluded to the maximum extent permitted by law.